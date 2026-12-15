/*
 * Demo application, the same source on every target (h7-rtos, h7-free, pc). Only the RTOS API
 * (src/os/include/rtos.h) and the HAL (src/bsp/include/hal_*.h) are used, so the backend underneath
 * can be swapped without touching this file. See src/walkthrough.md for a walk through the whole code.
 *
 * What runs, and how the pieces talk to each other:
 *
 *   software timer, every TIMER_PERIOD_MS (runs timer_callback in the timer task)
 *       sends "Welcome to queue" one char at a time into data_queue, then logs the status lines
 *   queue_receive_task  ("rx")
 *       collects chars until '\0', logs the string, pulses BLUE, notifies notification_task
 *   notification_task   ("notify")
 *       logs every notification bit; on DATA_RECEIVED gives blink_semaphore twice
 *   led_blink_task      ("blink")
 *       YELLOW heartbeat; every blink_semaphore it takes becomes one long blink, and it notifies
 *       notification_task when the LED goes on and off
 *   usb_task            ("usb")
 *       pumps TinyUSB (tud_task) so CN13 CDC keeps enumerating even when LOG_OUT=uart
 *   console_task        ("console", LOG_OUT=uart or cdc)
 *       sleeps until RX notifies it (CONSOLE_INPUT), then collects what was typed
 *       (./build.sh uart / pi-uart, the GUI; on the PC build, stdin) into lines and runs each
 *       as a shell command (shell.c: help, tasks, led, eth, fault, errors, status, reset)
 *
 * RTOS features shown: tasks, queue, software timer, direct-to-task notification, counting
 * semaphore, mutex (inside status.c), delays. LED roles are in led.h; DEMO= builds in demo.c.
 *
 * Docs: src/walkthrough.md "2. main()" and "3. What the tasks do"; docs/guides/console.md (what the
 *       output and LEDs should look like); src/os/include/rtos.h (every RTOS call used here).
 */

#include <stdint.h>
#include <inttypes.h>
#include <string.h>
#include "hal_cpu.h"
#include "hal_board.h"
#include "hal_clock.h"
#include "hal_processor_faults.h"
#include "led.h"
#include "log_output.h"
#include "log.h"
#include "status.h"
#include "shell.h"
#include "demo.h"
#include "hal_watchdog.h"
#include "hal_eth.h"
#include "hal_usb.h"
#if defined(LOG_OUT_CDC)
#include "drv/hal_usb_cdc.h"
#endif
#include "rtos.h"

#define WATCHDOG_TIMEOUT_MS	2000	//IWDG1; blink must feed within this

//Notification bits sent to notification_task. Each is one bit, so several can arrive at once
//and be told apart after a single notify_task_wait().
#define LED_BLINK_ON    	0x01	//blink task: YELLOW long blink started
#define LED_BLINK_OFF   	0x02	//blink task: YELLOW long blink ended
#define DATA_RECEIVED		0x04	//rx task: a whole string arrived

#define LED_BLINK_TIME_MS 	500		//long blink, one per semaphore
#define HEARTBEAT_PERIOD_MS	1000	//how long blink waits for the semaphore before a heartbeat flash
#define HEARTBEAT_FLASH_MS	50		//YELLOW on-time of a heartbeat flash
#define DATA_PULSE_MS		100		//blue pulse per received message
#define TIMER_PERIOD_MS 	5000	//software timer period: one message and one status report
#define RECEIVE_TIMEOUT_MS	20000	//rx and notify warn when nothing arrives for this long
#define MESSAGE_MAX			80		//queue length, and the longest string rx can collect
#define CONSOLE_INPUT		0x01	//console's notification bit: the UART received bytes
#define CONSOLE_IDLE_MS		1000	//console reads anyway after this long without a notification
#define ETH_POLL_MS		10	//ARP/ICMP RX poll period
#define USB_POLL_MS		1	//TinyUSB tud_task period (enumeration + CDC)

//Each log_write needs ~0.5-1 KB of stack (line buffer, vsnprintf, _write); exception frames come
//on top. The status line shows how much of it each task really uses.
#define TASK_STACK_BYTES	3072	//console shell + logging; 2048 was ~92% used
#define ETH_STACK_BYTES		3072	//eth_poll + logging (reply buffer is in .eth_dma)
//Same priority for the three application tasks: they take turns. The timer task runs above them
//(RTOS_PRIORITY_MAX), demo tasks below (1).
#define APP_PRIORITY		2

//Created in main() before the scheduler starts, read-only afterwards, so the tasks need no lock
static taskhandle_t led_blink_task_handle;
static taskhandle_t notification_task_handle;
static taskhandle_t queue_receive_task_handle;
static queuehandle_t data_queue_handle;			//chars from timer_callback to queue_receive_task
static semaphore_handle_t blink_semaphore_handle;	//one give = one long YELLOW blink

//The tasks and the timer callback, described at the top of the file
static void led_blink_task(void* parameters);
static void queue_receive_task(void* parameters);
static void notification_task(void* parameters);
static void console_task(void* parameters);
static void eth_task(void* parameters);
static void usb_task(void* parameters);
static void console_received(void *console_task_handle);
static void timer_callback(timerhandle_t timer_handle);

//Startup can't continue without its tasks and objects. The RTOS layer has already logged why
//(out of heap, out of task slots); this adds what was being created, then stops.
static void *check_created(void *handle, const char *what)
{
	if(handle == NULL)
	{
		LOG_ERR("boot", "could not create %s", what);
		cpu_halt();
	}
	return handle;
}

//Board bring-up, then creates the application's tasks and objects and hands over to the RTOS.
//Each numbered step depends on the ones before it.
int main(void)
{
	//1. Clock first: busy delays, SysTick, the UART baud rate and the SWO rate depend on SystemCoreClock
	hal_clock_init();

	//2. Log output (LOG_OUT: UART, semihosting or SWO); log lines and printf before this are dropped
	bool log_ok = log_output_init();

	//3. Give MemManage, BusFault and UsageFault their own handlers (instead of all becoming HardFault)
	enable_processor_faults();

	//4. LEDs, with all three flashed once: a visible sign that the board (re)started. Without a
	//log output nothing can be logged, so the red LED says it instead.
	bool leds_ok = led_init();
	led_lamp_test();
	if(!log_ok)
	{
		turn_on_led(RED);
	}

	//5. Boot banner: what is running (board, RTOS, build ID for './build.sh decode', git revision)
	//and why it started; an unexpected watchdog or brown-out reset shows up here
	LOG_INF("boot", "%s %s build=%08"PRIx32" git=%s (%s %s)", hal_board_name(), get_rtos_name(),
			hal_build_id(), GIT_REV, __DATE__, __TIME__);
	//Two lines: one line with the long reset-cause string and "tx and rx by DMA" was cut by
	//LOG_LINE_MAX (192, including colours).
	uint32_t baud = log_output_baud();	//0 for semihosting, which has no bit rate
	LOG_INF("boot", "reset cause: %s, clock: %s", hal_reset_cause(), hal_clock_name());
	if(baud != 0U)
	{
		const char *dma = log_output_dma();
		LOG_INF("boot", "log output: %s at %"PRIu32" baud%s%s%s", log_output_name(), baud,
				(dma[0] != '\0') ? ", " : "", dma, (dma[0] != '\0') ? " by DMA" : "");
	}
	else
	{
		LOG_INF("boot", "log output: %s", log_output_name());
	}
#if defined(COVERAGE)
	LOG_INF("boot", "coverage: on (host dump: ./build.sh coverage dump <target>)");
#endif
	if(!leds_ok)
	{
		LOG_ERR("boot", "GPIO driver failed: no LEDs");
	}

	//6. DEMO= experiments (nothing in a normal build). Fault demos never return from here.
	demo_start();

	//6b. Ethernet (RMII + LAN8742): static 192.168.1.61, ARP/ICMP. Fail soft — board still boots.
	if(!eth_init())
	{
		LOG_ERR("boot", "ETH init failed (no ping until fixed)");
	}

	//6c. User USB (CN13 OTG FS + TinyUSB). Always on H7 so the Pi sees CDC even if LOG_OUT=uart.
	//LOG_OUT=cdc also inits via the console driver; usb_board_init is idempotent.
	hal_usb_init();

	//7. Create everything the tasks use before any task runs: nothing below runs until run_scheduler()
	led_blink_task_handle     = check_created(create_task(led_blink_task, "blink", TASK_STACK_BYTES, APP_PRIORITY), "blink task");
	notification_task_handle  = check_created(create_task(notification_task, "notify", TASK_STACK_BYTES, APP_PRIORITY), "notify task");
	queue_receive_task_handle = check_created(create_task(queue_receive_task, "rx", TASK_STACK_BYTES, APP_PRIORITY), "rx task");
	data_queue_handle         = check_created(create_queue(MESSAGE_MAX, sizeof(char)), "data queue");
	//max 5: at most five long blinks can be pending; give_semaphore fails (harmlessly) beyond that
	blink_semaphore_handle    = check_created(create_counting_semaphore(5, 0), "blink semaphore");
	if(!status_init())
	{
		check_created(NULL, "status mutex");
	}
	status_watch_task(led_blink_task_handle);
	status_watch_task(notification_task_handle);
	status_watch_task(queue_receive_task_handle);
	{
		taskhandle_t eth = check_created(create_task(eth_task, "eth", ETH_STACK_BYTES, APP_PRIORITY), "eth task");
		status_watch_task(eth);
	}
	{
		taskhandle_t usb = check_created(create_task(usb_task, "usb", TASK_STACK_BYTES, APP_PRIORITY), "usb task");
		status_watch_task(usb);
	}
	if(log_output_can_read())
	{
		taskhandle_t console = check_created(create_task(console_task, "console", TASK_STACK_BYTES, APP_PRIORITY), "console task");
		status_watch_task(console);
		log_output_on_receive(console_received, console);
	}
	//Software timer before run_scheduler (no RTOS heap alloc after init; see coding_standard.md)
	check_created(create_and_start_software_timer(TIMER_PERIOD_MS, true, timer_callback), "software timer");

	//8. Independent watchdog (~2 s). Freeze-on-debug is set inside start; the blink task feeds it.
	//COVERAGE dumps take many seconds of running between File-I/O stops; IWDG would reset mid-dump.
#if defined(COVERAGE)
	LOG_INF("boot", "watchdog: skipped (COVERAGE=1; dump needs long File-I/O)");
#else
	LOG_INF("boot", "starting IWDG1 (~%d ms)", WATCHDOG_TIMEOUT_MS);
	log_output_flush();	//so a hang inside start is visible on the UART
	hal_watchdog_start(WATCHDOG_TIMEOUT_MS);
	LOG_INF("boot", "watchdog: IWDG1 running (fed by blink)");
#endif

	//9. Start the tasks. Never returns on the board; on the PC it waits for the threads.
	LOG_INF("boot", "starting the scheduler, a message every %d ms", TIMER_PERIOD_MS);
	run_scheduler();
	return 0;
}

//Runs in the timer task, every TIMER_PERIOD_MS. Sends the string one char at a time, including
//the '\0' that tells rx where it ends. Wait 0: a callback must not block the timer task, so a
//full queue is reported instead of waited on.
static void timer_callback(timerhandle_t timer_handle)
{
	const char data[] = "Welcome to queue";
	LOG_DBG("timer", "sending \"%s\" (%u bytes)", data, (unsigned)strlen(data));
	for(size_t index = 0; index < sizeof(data); index++)	//sizeof includes the '\0'
	{
		if(!send_to_queue(data_queue_handle, (void *)&data[index], 0))
		{
			LOG_ERR("timer", "data queue full at index %u", (unsigned)index);
			break;
		}
	}
	status_count_sent();
	status_report();
}

//YELLOW LED: a long blink per semaphore given, a short heartbeat flash when none came for a
//second. The software timer is created in main() before run_scheduler().
static void led_blink_task(void* parameters)
{
	LOG_DBG("blink", "started");
	while(1)
	{
		//Feed before each wait/blink so a ~1 s heartbeat or long blink stays inside the IWDG window
		if(demo_watchdog_feeding())
		{
			hal_watchdog_feed();
		}
		//Wait up to one heartbeat period for the semaphore.
		//  Taken: one long blink (notification_task gives two per received message).
		//  Timed out: nothing to show, just the short heartbeat flash.
		if(take_semaphore(blink_semaphore_handle, HEARTBEAT_PERIOD_MS))
		{
			turn_on_led(YELLOW);
			notify_task_setbit(notification_task_handle, LED_BLINK_ON);
			rtos_delay_ms(LED_BLINK_TIME_MS);
			if(demo_watchdog_feeding())
			{
				hal_watchdog_feed();
			}
			turn_off_led(YELLOW);
			notify_task_setbit(notification_task_handle, LED_BLINK_OFF);
			rtos_delay_ms(LED_BLINK_TIME_MS);
		}
		else
		{
			turn_on_led(YELLOW);
			rtos_delay_ms(HEARTBEAT_FLASH_MS);
			turn_off_led(YELLOW);
		}
	}
}

//Collects chars from the data queue until '\0', then reports the string
static void queue_receive_task(void* parameters)
{
	char data[MESSAGE_MAX];
	LOG_DBG("rx", "started");
	while(1)
	{
		memset(data, 0, sizeof(data));
		size_t index = 0;
		while(1)
		{
			//Blocks (the task sleeps, other tasks run) until a char arrives or the timeout passes
			if(!receive_from_queue(data_queue_handle, &data[index], RECEIVE_TIMEOUT_MS))
			{
				LOG_WRN("rx", "nothing received for %d ms", RECEIVE_TIMEOUT_MS);
				break;
			}
			if(data[index] == '\0')
			{
				LOG_INF("rx", "got \"%s\" (%u bytes)", data, (unsigned)index);
				status_count_received();
				notify_task_setbit(notification_task_handle, DATA_RECEIVED);
				turn_on_led(BLUE);
				rtos_delay_ms(DATA_PULSE_MS);
				turn_off_led(BLUE);
				break;
			}
			//A string longer than the buffer keeps overwriting the last slot instead of overflowing
			if(index < sizeof(data) - 1)
			{
				index++;
			}
		}
	}
}

//Waits for notification bits from the other tasks and acts on them; warns when nothing arrives
//for RECEIVE_TIMEOUT_MS (a sign the timer or rx task is stuck)
static void notification_task(void* parameters)
{
	LOG_DBG("notify", "started");
	for( ;; )
	{
		//Returns all bits set since the last call, and clears them
		uint32_t notification_value = 0;
		if(!notify_task_wait(RECEIVE_TIMEOUT_MS, &notification_value))
		{
			LOG_WRN("notify", "no notification for %d ms", RECEIVE_TIMEOUT_MS);
			continue;
		}
		//Debug: two lines per blink, every half second while blinking
		if((notification_value & LED_BLINK_ON) != 0)
		{
			LOG_DBG("notify", "LED_BLINK_ON");
		}
		if((notification_value & LED_BLINK_OFF) != 0)
		{
			LOG_DBG("notify", "LED_BLINK_OFF");
		}
		if((notification_value & DATA_RECEIVED) != 0)
		{
			//Two gives = two long blinks in led_blink_task
			LOG_DBG("notify", "DATA_RECEIVED, giving the blink semaphore twice");
			give_semaphore(blink_semaphore_handle);
			give_semaphore(blink_semaphore_handle);
		}
	}
}

//ARP/ICMP poll: answers ping on 192.168.1.61 when the RJ45 link is up.
static void eth_task(void* parameters)
{
	(void)parameters;
	LOG_DBG("eth", "started");
	while(1)
	{
		eth_poll();
		rtos_delay_ms(ETH_POLL_MS);
	}
}

//TinyUSB needs tud_task often; keep enumeration and CDC RX alive while other tasks sleep.
static void usb_task(void* parameters)
{
	(void)parameters;
	LOG_DBG("usb", "started");
	while(1)
	{
		hal_usb_task();
#if defined(LOG_OUT_CDC)
		/* Early boot lines may miss the host; re-announce when the ACM is opened. */
		if(hal_usb_cdc_take_host_open())
		{
			LOG_INF("boot", "log output: %s", log_output_name());
		}
#endif
		rtos_delay_ms(USB_POLL_MS);
	}
}

//Runs in the UART receive interrupt: only an interrupt-safe call, the task does the reading
static void console_received(void *console_task_handle)
{
	notify_task_setbit_from_isr(console_task_handle, CONSOLE_INPUT);
}

//Lines typed on the PC: bytes up to '\r' or '\n' (either ends a line, so any terminal setting
//works), each run as a shell command (shell.c). Reads never wait: the task reads until nothing is left, then
//sleeps until console_received notifies it, so it costs nothing while nobody types. Bytes that
//arrive between the last read and the wait leave the bit set, so the wait returns at once; the
//CONSOLE_IDLE_MS timeout only covers a lost notification. Control characters show as '?'.
static void console_task(void* parameters)
{
	char line[MESSAGE_MAX + 1];	//+1 for the '\0' shell_run needs
	size_t length = 0;
	bool truncated = false;	//bytes past MESSAGE_MAX were dropped (still drained from the UART)
	LOG_DBG("console", "started, type help and press Enter");
	while(1)
	{
		char chunk[16];
		uint32_t got = log_output_read(chunk, sizeof(chunk));
		if(got == 0U)
		{
			uint32_t bits;
			(void)notify_task_wait(CONSOLE_IDLE_MS, &bits);
			continue;
		}
		for(uint32_t i = 0; i < got; i++)
		{
			char c = chunk[i];
			if((c == '\r') || (c == '\n'))
			{
				if(length > 0U)
				{
					if(truncated)
					{
						LOG_WRN("console", "line longer than %d characters, cut", MESSAGE_MAX);
					}
					line[length] = '\0';
					shell_run(line);
					length = 0;
					truncated = false;
				}
			}
			else if(length < MESSAGE_MAX)
			{
				line[length++] = ((c < ' ') || (c > '~')) ? '?' : c;
			}
			else
			{
				truncated = true;	//still read so the RX ring does not overflow; not rx_dropped
			}
		}
	}
}
