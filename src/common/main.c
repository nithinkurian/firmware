#include <stdint.h>
#include <inttypes.h>
#include <stdio.h>
#include "hal_cpu.h"
#include "led.h"
#include "serial.h"
#include "log.h"
#include "hal_board.h"
#include "hal_clock.h"
#include "hal_processor_faults.h"
#include "demo.h"
#include "rtos.h"
#include <string.h>

/*
 * Demo application, the same on every RTOS backend (src/os/include/rtos.h):
 *
 *   software timer (every TIMER_PERIOD_MS) --"Welcome to queue"--> data queue, then a status line
 *   queue_receive_task   reads the string, pulses BLUE, notifies notification_task (DATA_RECEIVED)
 *   notification_task    logs each notification, gives the semaphore twice on DATA_RECEIVED
 *   led_blink_task       YELLOW heartbeat; each semaphore take adds a long blink (LED_BLINK_ON/OFF)
 *
 * The message counters are shared by the timer callback and queue_receive_task under a mutex.
 * LED roles are described in led.h; RED is driven by LOG_ERR and the fault handlers.
 * DEMO=<name> experiments are in demo.c.
 */

//notification bits sent to notification_task
#define LED_BLINK_ON    	0x01
#define LED_BLINK_OFF   	0x02
#define DATA_RECEIVED		0x04

#define LED_BLINK_TIME_MS 	500
#define HEARTBEAT_PERIOD_MS	1000
#define HEARTBEAT_FLASH_MS	50
#define DATA_PULSE_MS		100
#define TIMER_PERIOD_MS 	5000
#define RECEIVE_TIMEOUT_MS	20000
#define STATS_LOCK_MS		100
//Each log_write needs ~0.5-1 KB of stack (line buffer, vsnprintf, _write); exception frames come on top
#define TASK_STACK_BYTES	2048
#define APP_PRIORITY		2

//Semi hosting init function
extern void initialise_monitor_handles(void);

taskhandle_t led_blink_task_handle;
taskhandle_t notification_task_handle;
taskhandle_t queue_receive_task_handle;
queuehandle_t data_queue_handle;
semaphore_handle_t blink_semaphore_handle;
mutex_handle_t stats_mutex_handle;

static struct
{
	uint32_t sent;
	uint32_t received;
} stats;

void led_blink_task(void* parameters);
void queue_receive_task(void* parameters);
void notification_task(void* parameters);

void timer_callback( timerhandle_t timer_handle );

//Startup can't continue without its tasks and objects; the error is already logged by the RTOS layer
static void *check_created(void *handle, const char *what)
{
	if(handle == NULL)
	{
		LOG_ERR("boot", "could not create %s", what);
		cpu_halt();
	}
	return handle;
}

int main(void)
{
	//Clock first: busy delays, SysTick and the UART all depend on SystemCoreClock
	hal_clock_init();

	//Semi hosting init function
	initialise_monitor_handles();

	//enabling processor faults
	enable_processor_faults();

	//Initialize LED
	led_init();
	led_lamp_test();

	//Initialize USART
	serial_init();

	//Boot banner: what is running (board, RTOS, build ID for './build.sh decode', git revision)
	//and why it started; an unexpected watchdog or brown-out reset shows up here
	LOG_INF("boot", "%s %s build=%08"PRIx32" git=%s (%s %s)", hal_board_name(), get_rtos_name(),
			hal_build_id(), GIT_REV, __DATE__, __TIME__);
	LOG_INF("boot", "reset cause: %s, clock: %s", hal_reset_cause(), hal_clock_name());

	demo_start();

	led_blink_task_handle     = check_created(create_task(led_blink_task, "blink", TASK_STACK_BYTES, APP_PRIORITY), "blink task");
	notification_task_handle  = check_created(create_task(notification_task, "notify", TASK_STACK_BYTES, APP_PRIORITY), "notify task");
	queue_receive_task_handle = check_created(create_task(queue_receive_task, "rx", TASK_STACK_BYTES, APP_PRIORITY), "rx task");
	data_queue_handle         = check_created(create_queue(80, sizeof(char)), "data queue");
	blink_semaphore_handle    = check_created(create_counting_semaphore(5, 0), "blink semaphore");
	stats_mutex_handle        = check_created(create_mutex(), "stats mutex");
	run_scheduler();

}

//"name=bytes" of never used stack per task, n/a where the backend can't measure it
static int format_stack_unused(char *out, size_t size, taskhandle_t task)
{
	uint32_t unused = get_task_stack_unused(task);
	if(unused == RTOS_STACK_UNKNOWN)
	{
		return snprintf(out, size, " %s=n/a", get_task_name(task));
	}
	return snprintf(out, size, " %s=%"PRIu32, get_task_name(task), unused);
}

static void log_status(void)
{
	uint32_t sent = 0, received = 0;
	if(take_mutex(stats_mutex_handle, STATS_LOCK_MS))
	{
		sent = stats.sent;
		received = stats.received;
		give_mutex(stats_mutex_handle);
	}

	taskhandle_t tasks[] = { led_blink_task_handle, notification_task_handle, queue_receive_task_handle, get_timer_task() };
	char stacks[96] = "";
	size_t used = 0;
	for(size_t i = 0; i < sizeof(tasks) / sizeof(tasks[0]) && used < sizeof(stacks); i++)
	{
		if(tasks[i] != NULL)
		{
			used += format_stack_unused(stacks + used, sizeof(stacks) - used, tasks[i]);
		}
	}
	LOG_INF("status", "sent=%"PRIu32" received=%"PRIu32" stack unused (bytes):%s", sent, received, stacks);
}

//Runs in the timer manager task: sends the string one char at a time, including the '\0'
void timer_callback( timerhandle_t timer_handle )
{
	uint8_t index = 0;
	char data[] = "Welcome to queue";
	LOG_INF("timer", "sending \"%s\" (%u bytes)", data, (unsigned)strlen(data));
	do
	{
		if(!send_to_queue(data_queue_handle,&data[index], 0))
		{
			LOG_ERR("timer", "data queue full at index %u", (unsigned)index);
			break;
		}
	}
	while(data[index++]!='\0');

	if(take_mutex(stats_mutex_handle, STATS_LOCK_MS))
	{
		stats.sent++;
		give_mutex(stats_mutex_handle);
	}
	log_status();
}

void led_blink_task(void* parameters)
{
	LOG_INF("blink", "started");
	check_created(create_and_start_software_timer(TIMER_PERIOD_MS,true,timer_callback), "software timer");
	while(1)
	{
		//No semaphore within a heartbeat period: short flash. Each give from notification_task
		//adds one long blink instead, so a received message shows as two long blinks.
		if(take_semaphore(blink_semaphore_handle,HEARTBEAT_PERIOD_MS))
		{
			turn_on_led(YELLOW);
			notify_task_setbit(notification_task_handle,LED_BLINK_ON);
			rtos_delay_ms(LED_BLINK_TIME_MS);
			turn_off_led(YELLOW);
			notify_task_setbit(notification_task_handle,LED_BLINK_OFF);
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
void queue_receive_task(void* parameters)
{

	char data[80];
	LOG_INF("rx", "started");
	while(1)
	{
		memset(data,0,sizeof(data));
		uint8_t index = 0;
		while(1)
		{
			if(!receive_from_queue(data_queue_handle,&data[index], RECEIVE_TIMEOUT_MS))
			{
				LOG_WRN("rx", "nothing received for %d ms", RECEIVE_TIMEOUT_MS);
				break;
			}
			if(data[index]=='\0')
			{
				LOG_INF("rx", "got \"%s\" (%u bytes)", data, (unsigned)index);
				if(take_mutex(stats_mutex_handle, STATS_LOCK_MS))
				{
					stats.received++;
					give_mutex(stats_mutex_handle);
				}
				notify_task_setbit(notification_task_handle,DATA_RECEIVED);
				turn_on_led(BLUE);
				rtos_delay_ms(DATA_PULSE_MS);
				turn_off_led(BLUE);
				break;
			}
			if(index < sizeof(data) - 1)
			{
				index++;
			}
		}
	}

}


void notification_task(void* parameters)
{
	LOG_INF("notify", "started");
	for( ;; )
	{
		uint32_t notification_value = 0;
		if(!notify_task_wait(RECEIVE_TIMEOUT_MS,&notification_value))
		{
			LOG_WRN("notify", "no notification for %d ms", RECEIVE_TIMEOUT_MS);
			continue;
		}
		LOG_DBG("notify", "value 0x%08"PRIx32, notification_value);
		if( ( notification_value & LED_BLINK_ON ) != 0 )
		{
			LOG_INF("notify", "LED_BLINK_ON");
		}
		if( ( notification_value & LED_BLINK_OFF ) != 0 )
		{
			LOG_INF("notify", "LED_BLINK_OFF");
		}
		if( ( notification_value & DATA_RECEIVED ) != 0 )
		{
			LOG_INF("notify", "DATA_RECEIVED, giving the blink semaphore twice");
			give_semaphore(blink_semaphore_handle);
			give_semaphore(blink_semaphore_handle);
		}
	}
}
