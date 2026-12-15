/*
 * Host test for the console shell in src/app/shell.c: word splitting, command lookup, argument
 * checks and what each command calls. Everything below the shell is a stub that records what
 * happened; log lines are kept as "<level> <text>".
 *   gcc -Wall -Isrc/app/include -Isrc/services/include -Isrc/bsp/include -Isrc/os/include test/test_shell.c src/app/shell.c -o /tmp/t && /tmp/t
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
#include "rtos.h"
#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define MAX_LINES	32
static char lines[MAX_LINES][160];
static int line_count;

void log_write(int level, const char *tag, const char *format, ...)
{
	if(line_count >= MAX_LINES || strcmp(tag, "shell") != 0)
	{
		return;
	}
	char *out = lines[line_count++];
	int n = snprintf(out, sizeof(lines[0]), "%c ", "?EWID"[level]);
	va_list args;
	va_start(args, format);
	vsnprintf(out + n, sizeof(lines[0]) - (size_t)n, format, args);
	va_end(args);
}

static int led_state[LED_COUNT];
void turn_on_led(led_t led) { led_state[led] = 1; }
void turn_off_led(led_t led) { led_state[led] = 0; }

static uint16_t bench_mask;
void bench_leds_set_mask(uint16_t mask) { bench_mask = mask; }
void bench_leds_clear(void) { bench_mask = 0; }
uint16_t bench_leds_get_mask(void) { return bench_mask; }
void bench_leds_sweep(void) { bench_mask = 0xffff; }

static bool has_errors = true;
static int errors_cleared;
bool log_output_errors(log_output_errors_t *errors)
{
	*errors = (log_output_errors_t){ .overrun = 1, .framing = 2, .noise = 3, .parity = 4, .dropped = 5 };
	return has_errors;
}
bool log_output_clear_errors(void) { errors_cleared++; return has_errors; }
const char *log_output_name(void) { return has_errors ? "uart" : "swo"; }

static int status_reports;
void status_report(void) { status_reports++; }

void eth_get_ip(uint8_t ip[4])
{
	ip[0] = ETH_IP_A;
	ip[1] = ETH_IP_B;
	ip[2] = ETH_IP_C;
	ip[3] = ETH_IP_D;
}
void eth_get_mac(uint8_t mac[6])
{
	memset(mac, 0, 6);
	mac[0] = 0x02;
}
bool eth_link_is_up(void) { return true; }
uint32_t eth_rx_frames(void) { return 1; }
uint32_t eth_tx_frames(void) { return 2; }
uint32_t eth_http_hits(void) { return 3; }

static jmp_buf reset_jump;
void cpu_reset(void) { longjmp(reset_jump, 1); }

static const char *fault_called;
static bool fault_supported;
bool hal_demo_fault_undefined_instruction(void) { fault_called = "undef"; return fault_supported; }
bool hal_demo_fault_invalid_state(void) { fault_called = "invstate"; return fault_supported; }
bool hal_demo_fault_divide_by_zero(void) { fault_called = "div0"; return fault_supported; }

static int dummy_tasks[3];
static uint64_t run_times[3];	//per task, in the same unit as fake_now
static uint64_t fake_now;
static uint32_t fake_tick;
uint32_t get_task_list(task_info_t *list, uint32_t max)
{
	static const task_info_t all[] = {
		{ &dummy_tasks[0], "idle", 0, TASK_STATE_READY, 0 },
		{ &dummy_tasks[1], "timer", 7, TASK_STATE_BLOCKED, 0 },
		{ &dummy_tasks[2], "console", 2, TASK_STATE_RUNNING, 0 },
	};
	for(uint32_t i = 0; i < 3 && i < max; i++)
	{
		list[i] = all[i];
		list[i].run_time = run_times[i];
	}
	return 3;
}
uint64_t get_run_time_now(void) { return fake_now; }
uint32_t get_rtos_tick_count(void) { return fake_tick; }
char *get_rtos_name() { return "test"; }
bool get_task_stack_usage(taskhandle_t task, uint32_t *used, uint32_t *size)
{
	if(task == &dummy_tasks[0])
	{
		return false;	//not measured: shows "-"
	}
	*used = 512;
	*size = 2048;
	return true;
}

static int failures;
#define CHECK(cond) do { if(!(cond)) { printf("FAIL line %d: %s\n", __LINE__, #cond); failures++; } } while(0)

//Runs a copy of text (shell_run changes its argument) with a fresh log
static void run(const char *text)
{
	static char line[128];
	snprintf(line, sizeof(line), "%s", text);
	line_count = 0;
	shell_run(line);
}

static bool logged(const char *text)
{
	for(int i = 0; i < line_count; i++)
	{
		if(strcmp(lines[i], text) == 0)
		{
			return true;
		}
	}
	return false;
}

int main(void)
{
	//splitting: runs of spaces and tabs separate, leading and trailing ones vanish
	char text[] = "  led\t red   on ";
	char *words[SHELL_MAX_WORDS];
	CHECK(shell_split(text, words, SHELL_MAX_WORDS) == 3);
	CHECK(strcmp(words[0], "led") == 0 && strcmp(words[1], "red") == 0 && strcmp(words[2], "on") == 0);
	char empty[] = " \t ";
	CHECK(shell_split(empty, words, SHELL_MAX_WORDS) == 0);
	char many[] = "a b c";
	CHECK(shell_split(many, words, 2) == 3);	//more than max

	//blank lines do nothing, not even the echo
	run("   ");
	CHECK(line_count == 0);

	//every command line is echoed first
	run("help");
	CHECK(line_count == 10);	/* echo + help/tasks/led/leds/fault/errors/status/eth/reset */
	CHECK(strcmp(lines[0], "I > help") == 0);
	CHECK(strncmp(lines[1], "I help ", 7) == 0);

	run("bogus 1 2");
	CHECK(logged("W unknown command \"bogus\", type help"));
	run("a b c d e f g");
	CHECK(logged("W too many words (at most 6)"));
	run("help me");
	CHECK(logged("W usage: help"));
	/* Board has no shell "coverage" (host Dump board). PC only registers it with COVERAGE=1. */
	run("coverage");
	CHECK(logged("W unknown command \"coverage\", type help"));

	run("leds");
	CHECK(logged("I bench mask 0x0000"));
	run("leds 0xa5a5");
	CHECK(bench_mask == 0xa5a5);
	CHECK(logged("I bench mask 0xa5a5"));
	run("leds sweep");
	CHECK(bench_mask == 0xffff);
	run("leds nope");
	CHECK(logged("W usage: leds [mask|sweep]  (mask 0..0xffff)"));

	//led: both words checked
	run("led red on");
	CHECK(led_state[RED] == 1);
	CHECK(logged("I red on"));
	run("led red off");
	CHECK(led_state[RED] == 0);
	run("led pink on");
	CHECK(logged("W usage: led <yellow|blue|red> <on|off>"));
	run("led blue dim");
	CHECK(led_state[BLUE] == 0);
	CHECK(logged("W usage: led <yellow|blue|red> <on|off>"));
	run("led red");
	CHECK(logged("W usage: led <yellow|blue|red> <on|off>"));

	//tasks: a header, one line per task ("-" where the stack isn't measured) and the cpu window.
	//The first call measures from the start, later ones from the previous call.
	run_times[0] = 900; run_times[1] = 75; run_times[2] = 25;
	fake_now = 1000; fake_tick = 100;
	run("tasks");
	CHECK(line_count == 6);
	CHECK(logged("I task       pri  state        cpu  stack used/size"));
	CHECK(logged("I idle         0  ready      90.0%  -"));
	CHECK(logged("I timer        7  blocked     7.5%  512/2048 (25%)"));
	CHECK(logged("I console      2  running     2.5%  512/2048 (25%)"));
	CHECK(logged("I cpu since the start"));
	run_times[0] = 900 + 33300; run_times[1] = 75 + 66690; run_times[2] = 25 + 10;
	fake_now = 1000 + 100000; fake_tick = 350;
	run("tasks");
	CHECK(logged("I idle         0  ready      33.3%  -"));
	CHECK(logged("I timer        7  blocked    66.7%  512/2048 (25%)"));
	CHECK(logged("I console      2  running    <0.1%  512/2048 (25%)"));	//ran, but under 0.05%
	CHECK(logged("I cpu over the last 250 ms"));
	run_times[0] += 100;
	fake_now += 100;
	run("tasks");
	CHECK(logged("I console      2  running     0.0%  512/2048 (25%)"));	//didn't run at all
	fake_now = 0;	//a backend without a run time clock
	run("tasks");
	CHECK(logged("I idle         0  ready          -  -"));
	CHECK(logged("I cpu not measured on test"));

	//errors: shows, clears, and says so when the output has no counters
	run("errors");
	CHECK(logged("I errors: overrun=1 framing=2 noise=3 parity=4 dropped=5"));
	run("errors clear");
	CHECK(errors_cleared == 1 && logged("I errors cleared"));
	run("errors wipe");
	CHECK(errors_cleared == 1 && logged("W usage: errors [clear]"));
	has_errors = false;
	run("errors");
	CHECK(logged("W no error counters on log output swo"));
	has_errors = true;

	run("status");
	CHECK(status_reports == 1);

	run("eth");
	CHECK(logged("I link up  192.168.1.61  02:00:00:00:00:00  rx=1 tx=2 http=3"));
	CHECK(logged("I HTTP GET / → http://192.168.1.61/"));

	//fault: the right trigger; a target that can't do it says so
	fault_supported = false;
	run("fault div0");
	CHECK(fault_called != NULL && strcmp(fault_called, "div0") == 0);
	CHECK(logged("W fault div0 is not possible on this target"));
	run("fault invstate");
	CHECK(strcmp(fault_called, "invstate") == 0);
	fault_called = NULL;
	run("fault segv");
	CHECK(fault_called == NULL);
	CHECK(logged("W usage: fault <undef|invstate|div0>"));

	//reset: logs, then cpu_reset()
	if(setjmp(reset_jump) == 0)
	{
		run("reset");
		CHECK(!"cpu_reset not called");
	}
	CHECK(logged("I resetting"));

	printf(failures ? "%d failure(s)\n" : "shell tests passed\n", failures);
	return failures ? 1 : 0;
}
