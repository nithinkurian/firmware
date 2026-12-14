/*
 * Command shell (shell.h): a table of commands, each with its usage and a handler. shell_run()
 * echoes the line, splits it into words, finds the command and checks the number of arguments
 * before calling the handler, so handlers only check what the words say.
 *
 * Adding a command: write a handler, add a row to commands[], add it to the list in shell.h and
 * docs/guides/console.md.
 *
 * Docs: docs/guides/console.md "Typing"; src/os/include/rtos.h (get_task_list, get_task_stack_usage).
 */

#include "shell.h"
#include "log.h"
#include "led.h"
#include "bench_leds.h"
#include "log_output.h"
#include "status.h"
#include "hal_cpu.h"
#include "hal_demo.h"
#include "hal_eth.h"
#include "hal_watchdog.h"
#include "rtos.h"
#include <errno.h>
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern char **environ;	/* newlib; set GCOV_PREFIX for dump */

#define TAG				"shell"
#define SHELL_MAX_TASKS	12		//rows tasks can show; more tasks are counted but not listed

#if defined(COVERAGE)
void __gcov_dump(void);
#if defined(STM32)
void gcov_mem_begin(void);
void gcov_mem_end(void);
extern uint32_t gcov_bundle_len;
extern uint32_t gcov_bundle_files;

/* GDB "call firmware_gcov_dump()" runs on the halted task's SP (~3 KiB). __gcov_dump needs much
 * more; overflow into the next TCB was Error writing / Skip, then a garbled stack-overflow name.
 * Dump on a dedicated stack. Use no_profile_instrument_function so --coverage does not insert
 * counter updates that clobber the saved SP around the stack switch. */
#define GCOV_DUMP_STACK_BYTES	16384U
static uint64_t gcov_dump_stack[GCOV_DUMP_STACK_BYTES / sizeof(uint64_t)];

__attribute__((noinline, no_profile_instrument_function))
static void gcov_dump_body(void)
{
	/* SysTick CSR: stop the scheduler without masking USART/DMA IRQs (logging still works). */
	volatile uint32_t *const syst_csr = (volatile uint32_t *)0xE000E010u;
	/* Paths under /tmp/firmware_gcda/… (strip abs build/scons); data stays in RAM for GDB. */
#ifndef GCOV_PREFIX_STRIP
#define GCOV_PREFIX_STRIP	6
#endif
#define GCOV_STRIP_STR_HELPER(x)	#x
#define GCOV_STRIP_STR(x)		GCOV_STRIP_STR_HELPER(x)
	static char gcov_prefix_env[] = "GCOV_PREFIX=/tmp/firmware_gcda";
	static char gcov_strip_env[] = "GCOV_PREFIX_STRIP=" GCOV_STRIP_STR(GCOV_PREFIX_STRIP);
	static char *gcov_environ[] = { gcov_prefix_env, gcov_strip_env, NULL };

	LOG_INF(TAG, "gcov dump start (in-RAM bundle → GDB dump memory)");
	log_output_flush();

	environ = gcov_environ;
	gcov_mem_begin();

	uint32_t csr = *syst_csr;
	*syst_csr = csr & ~1u;
	__gcov_dump();
	*syst_csr = csr;

	gcov_mem_end();
	LOG_INF(TAG, "gcov dump done (%" PRIu32 " files, %" PRIu32 " bytes)",
		gcov_bundle_files, gcov_bundle_len);
	log_output_flush();
}

/* Called by ./build.sh coverage dump / GUI Dump board via GDB. Not the UART shell button. */
__attribute__((noinline, no_profile_instrument_function))
void firmware_gcov_dump(void)
{
	uint32_t alt_sp =
		((uint32_t)&gcov_dump_stack[GCOV_DUMP_STACK_BYTES / sizeof(uint64_t)]) & ~7u;
	uint32_t saved_sp;

	__asm__ __volatile__(
		"mov %[saved], sp\n\t"
		"mov sp, %[alt]\n\t"
		: [saved] "=&r"(saved_sp)
		: [alt] "r"(alt_sp)
		: "memory"
	);
	gcov_dump_body();
	__asm__ __volatile__(
		"mov sp, %[saved]\n\t"
		:
		: [saved] "r"(saved_sp)
		: "memory"
	);
}
#endif
#endif


typedef struct
{
	const char *name;
	const char *usage;
	const char *help;
	int min_args;	//words after the command
	int max_args;
	void (*run)(int argc, char *argv[]);	//argv[0] is the command
} command_t;

static void cmd_help(int argc, char *argv[]);
static void cmd_tasks(int argc, char *argv[]);
static void cmd_led(int argc, char *argv[]);
static void cmd_leds(int argc, char *argv[]);
static void cmd_fault(int argc, char *argv[]);
static void cmd_errors(int argc, char *argv[]);
static void cmd_status(int argc, char *argv[]);
static void cmd_eth(int argc, char *argv[]);
#if defined(COVERAGE) && !defined(STM32)
static void cmd_coverage(int argc, char *argv[]);
#endif
static void cmd_reset(int argc, char *argv[]);

static const command_t commands[] =
{
	{ "help",     "help",                           "this list",                                  0, 0, cmd_help },
	{ "tasks",    "tasks",                          "every task: priority, state, cpu, stack",    0, 0, cmd_tasks },
	{ "led",      "led <yellow|blue|red> <on|off>", "switch an LED (the tasks also drive them)",   2, 2, cmd_led },
	{ "leds",     "leds [mask|sweep]",              "bench 16-LED bank (hex mask or chase)",      0, 1, cmd_leds },
	{ "fault",    "fault <undef|invstate|div0>",    "UsageFault in this task (board only)",       1, 1, cmd_fault },
	{ "errors",   "errors [clear]",                 "console UART receive errors",                0, 1, cmd_errors },
	{ "status",   "status",                         "message counters and stack report now",      0, 0, cmd_status },
	{ "eth",      "eth",                            "link, IP, MAC, RX/TX, HTTP hits (:80)",      0, 0, cmd_eth },
#if defined(COVERAGE) && !defined(STM32)
	/* Board dump is host-only (GDB fileio); UART "coverage" was just a hint. PC can still dump. */
	{ "coverage", "coverage",                       "write gcov .gcda on this host",              0, 0, cmd_coverage },
#endif
	{ "reset",    "reset",                          "start over, as from power-on",               0, 0, cmd_reset },
};
#define COMMAND_COUNT	(sizeof(commands) / sizeof(commands[0]))

int shell_split(char *line, char *words[], int max)
{
	int count = 0;
	char *p = line;
	while(*p != '\0')
	{
		while((*p == ' ') || (*p == '\t'))
		{
			*p++ = '\0';
		}
		if(*p == '\0')
		{
			break;
		}
		if(count == max)
		{
			return max + 1;
		}
		words[count++] = p;
		while((*p != '\0') && (*p != ' ') && (*p != '\t'))
		{
			p++;
		}
	}
	return count;
}

void shell_run(char *line)
{
	char *words[SHELL_MAX_WORDS];
	if(line[strspn(line, " \t")] == '\0')
	{
		return;
	}
	LOG_INF(TAG, "> %s", line);	//before the split, which cuts the line into words
	int count = shell_split(line, words, SHELL_MAX_WORDS);
	if(count > SHELL_MAX_WORDS)
	{
		LOG_WRN(TAG, "too many words (at most %d)", SHELL_MAX_WORDS);
		return;
	}
	for(size_t i = 0; i < COMMAND_COUNT; i++)
	{
		const command_t *command = &commands[i];
		if(strcmp(words[0], command->name) != 0)
		{
			continue;
		}
		int args = count - 1;
		if((args < command->min_args) || (args > command->max_args))
		{
			LOG_WRN(TAG, "usage: %s", command->usage);
			return;
		}
		command->run(count, words);
		return;
	}
	LOG_WRN(TAG, "unknown command \"%s\", type help", words[0]);
}

static void cmd_help(int argc, char *argv[])
{
	(void)argc;
	(void)argv;
	for(size_t i = 0; i < COMMAND_COUNT; i++)
	{
		LOG_INF(TAG, "%-31s %s", commands[i].usage, commands[i].help);
	}
}

static const char *state_name(task_state_t state)
{
	switch(state)
	{
		case TASK_STATE_RUNNING:   return "running";
		case TASK_STATE_READY:     return "ready";
		case TASK_STATE_BLOCKED:   return "blocked";
		case TASK_STATE_SUSPENDED: return "suspended";
		default:                   return "-";
	}
}

//CPU use is measured from one tasks command to the next: the run time counters and the clock
//from the previous call are kept here (the first call measures from the start). Only the
//console task runs commands, so no lock.
static struct
{
	taskhandle_t handle;
	uint64_t run_time;
} previous[SHELL_MAX_TASKS];
static uint64_t previous_now;
static uint32_t previous_tick;
static bool measured_before;

static uint64_t previous_run_time(const taskhandle_t handle)
{
	for(int i = 0; i < SHELL_MAX_TASKS; i++)
	{
		if(previous[i].handle == handle)
		{
			return previous[i].run_time;
		}
	}
	return 0;	//new task: all of its run time is in this window
}

//"12.3%" of window, "<0.1%" for a task that ran but rounds to 0.0, or "-" when the backend has
//no run time clock. Integer tenths: printf with floats isn't linked in on the board.
static void format_cpu(char *out, size_t size, uint64_t used, uint64_t window)
{
	if(window == 0U)
	{
		snprintf(out, size, "-");
		return;
	}
	uint64_t tenths = (used * 1000U + window / 2U) / window;
	if((tenths == 0U) && (used != 0U))
	{
		snprintf(out, size, "<0.1%%");
		return;
	}
	snprintf(out, size, "%u.%u%%", (unsigned)(tenths / 10U), (unsigned)(tenths % 10U));
}

//One line per task. The caller (the console task) is the running one. On the board the idle
//task's cpu is the free CPU time.
static void cmd_tasks(int argc, char *argv[])
{
	(void)argc;
	(void)argv;
	task_info_t list[SHELL_MAX_TASKS];
	uint32_t count = get_task_list(list, SHELL_MAX_TASKS);
	uint64_t now = get_run_time_now();
	uint32_t tick = get_rtos_tick_count();
	uint32_t shown = (count < SHELL_MAX_TASKS) ? count : SHELL_MAX_TASKS;
	uint64_t window = (now != 0U) ? now - previous_now : 0U;
	LOG_INF(TAG, "%-10s %3s  %-9s %6s  %s", "task", "pri", "state", "cpu", "stack used/size");
	for(uint32_t i = 0; i < shown; i++)
	{
		char stack[32] = "-";	//pthread, or a FreeRTOS task whose size isn't known
		uint32_t used, size;
		if(get_task_stack_usage(list[i].handle, &used, &size) && (size != 0U))
		{
			snprintf(stack, sizeof(stack), "%"PRIu32"/%"PRIu32" (%"PRIu32"%%)", used, size, used * 100U / size);
		}
		char cpu[12];
		format_cpu(cpu, sizeof(cpu), list[i].run_time - previous_run_time(list[i].handle), window);
		LOG_INF(TAG, "%-10s %3u  %-9s %6s  %s", list[i].name, (unsigned)list[i].priority,
				state_name(list[i].state), cpu, stack);
	}
	if(count > shown)
	{
		LOG_INF(TAG, "... and %"PRIu32" more", count - shown);
	}
	if(now == 0U)
	{
		LOG_INF(TAG, "cpu not measured on %s", get_rtos_name());
	}
	else if(measured_before)
	{
		LOG_INF(TAG, "cpu over the last %"PRIu32" ms", tick - previous_tick);
	}
	else
	{
		LOG_INF(TAG, "cpu since the start");
	}
	for(uint32_t i = 0; i < SHELL_MAX_TASKS; i++)
	{
		previous[i].handle = (i < shown) ? list[i].handle : NULL;
		previous[i].run_time = (i < shown) ? list[i].run_time : 0U;
	}
	previous_now = now;
	previous_tick = tick;
	measured_before = true;
}

static void cmd_led(int argc, char *argv[])
{
	(void)argc;
	static const char *const names[LED_COUNT] = { [YELLOW] = "yellow", [BLUE] = "blue", [RED] = "red" };
	int led = -1;
	for(int i = 0; i < LED_COUNT; i++)
	{
		if(strcmp(argv[1], names[i]) == 0)
		{
			led = i;
		}
	}
	bool on = (strcmp(argv[2], "on") == 0);
	if((led < 0) || (!on && (strcmp(argv[2], "off") != 0)))
	{
		LOG_WRN(TAG, "usage: led <yellow|blue|red> <on|off>");
		return;
	}
	if(on)
	{
		turn_on_led((led_t)led);
	}
	else
	{
		turn_off_led((led_t)led);
	}
	LOG_INF(TAG, "%s %s", names[led], on ? "on" : "off");
}

static void cmd_leds(int argc, char *argv[])
{
	if(argc == 1)
	{
		LOG_INF(TAG, "bench mask 0x%04" PRIx16, bench_leds_get_mask());
		return;
	}
	if(strcmp(argv[1], "sweep") == 0)
	{
		LOG_INF(TAG, "bench sweep");
		bench_leds_sweep();
		return;
	}
	{
		char *end = NULL;
		unsigned long value = strtoul(argv[1], &end, 0);
		if((end == argv[1]) || (*end != '\0') || (value > 0xffffUL))
		{
			LOG_WRN(TAG, "usage: leds [mask|sweep]  (mask 0..0xffff)");
			return;
		}
		bench_leds_set_mask((uint16_t)value);
		LOG_INF(TAG, "bench mask 0x%04" PRIx16, bench_leds_get_mask());
	}
}

//On the board these don't return: the UsageFault handler prints the dump (with this task's
//stack, PSP) and stops. The PC versions return false without doing anything.
static void cmd_fault(int argc, char *argv[])
{
	(void)argc;
	bool (*trigger)(void) = NULL;
	if(strcmp(argv[1], "undef") == 0)
	{
		trigger = hal_demo_fault_undefined_instruction;
	}
	else if(strcmp(argv[1], "invstate") == 0)
	{
		trigger = hal_demo_fault_invalid_state;
	}
	else if(strcmp(argv[1], "div0") == 0)
	{
		trigger = hal_demo_fault_divide_by_zero;
	}
	else
	{
		LOG_WRN(TAG, "usage: fault <undef|invstate|div0>");
		return;
	}
	LOG_INF(TAG, "fault %s: expect a fault dump, then the board stops", argv[1]);
	if(!trigger())
	{
		LOG_WRN(TAG, "fault %s is not possible on this target", argv[1]);
	}
}

static void cmd_errors(int argc, char *argv[])
{
	if(argc == 2)
	{
		if(strcmp(argv[1], "clear") != 0)
		{
			LOG_WRN(TAG, "usage: errors [clear]");
		}
		else if(log_output_clear_errors())
		{
			LOG_INF(TAG, "errors cleared");
		}
		else
		{
			LOG_WRN(TAG, "no error counters on log output %s", log_output_name());
		}
		return;
	}
	log_output_errors_t errors;
	if(!log_output_errors(&errors))
	{
		LOG_WRN(TAG, "no error counters on log output %s", log_output_name());
		return;
	}
	LOG_INF(TAG, "errors: overrun=%"PRIu32" framing=%"PRIu32" noise=%"PRIu32" parity=%"PRIu32" dropped=%"PRIu32,
			errors.overrun, errors.framing, errors.noise, errors.parity, errors.dropped);
}

static void cmd_status(int argc, char *argv[])
{
	(void)argc;
	(void)argv;
	status_report();
}

static void cmd_eth(int argc, char *argv[])
{
	(void)argc;
	(void)argv;
	uint8_t ip[4];
	uint8_t mac[6];
	eth_get_ip(ip);
	eth_get_mac(mac);
	LOG_INF(TAG, "link %s  %u.%u.%u.%u  %02x:%02x:%02x:%02x:%02x:%02x  rx=%"PRIu32" tx=%"PRIu32" http=%"PRIu32,
		eth_link_is_up() ? "up" : "down",
		ip[0], ip[1], ip[2], ip[3],
		mac[0], mac[1], mac[2], mac[3], mac[4], mac[5],
		eth_rx_frames(), eth_tx_frames(), eth_http_hits());
	LOG_INF(TAG, "HTTP GET / → http://%u.%u.%u.%u/", ip[0], ip[1], ip[2], ip[3]);
}

#if defined(COVERAGE) && !defined(STM32)
static void cmd_coverage(int argc, char *argv[])
{
	(void)argc;
	(void)argv;
	LOG_INF(TAG, "dumping gcov (.gcda)");
	log_output_flush();
	hal_watchdog_feed();
	__gcov_dump();
	hal_watchdog_feed();
	LOG_INF(TAG, "gcov dump done");
}
#endif

static void cmd_reset(int argc, char *argv[])
{
	(void)argc;
	(void)argv;
	LOG_INF(TAG, "resetting");
	cpu_reset();
}
