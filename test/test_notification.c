/*
 * Host test for task notifications in src/os/kernel/notification.c, mainly
 * notify_task_setbit_from_isr(): the UART receive interrupt uses it to wake the console task.
 * The port is faked: the critical section is a depth counter, and port_wait() can run an
 * "interrupt" while the task sleeps, the way a handler fires on the board.
 *   gcc -Wall -Isrc/os/kernel/include -Isrc/os/include test/test_notification.c src/os/kernel/notification.c -o /tmp/t && /tmp/t
 */

#include "kernel.h"
#include <setjmp.h>
#include <stdio.h>

static kernel_task_t console = { .name = "console" };
static kernel_task_t *current = &console;

static uint32_t fake_now;
static int critical_depth;
static int critical_misuse;	//exit without enter, or wait not at depth 1
static const void *last_woken;
static int wakes;
static uint32_t isr_after_ticks;	//0: no interrupt while waiting
static uint32_t isr_bit;

uint32_t get_rtos_tick_count() { return fake_now; }
kernel_task_t *port_current_task(void) { return current; }
void port_enter_critical(void) { critical_depth++; }
void port_exit_critical(void)
{
	if(critical_depth == 0) { critical_misuse++; return; }
	critical_depth--;
}
void port_wake(const void *object) { last_woken = object; wakes++; }

//Leaves the critical section while "sleeping", as the port rules say, and lets the interrupt
//come if it is due within the wait; otherwise sleeps the whole time
void port_wait(const void *object, uint32_t ticks)
{
	if(critical_depth != 1) { critical_misuse++; }
	critical_depth--;
	if((isr_after_ticks != 0U) && (isr_after_ticks <= ticks))
	{
		fake_now += isr_after_ticks;
		isr_after_ticks = 0U;
		notify_task_setbit_from_isr(&console, isr_bit);
	}
	else
	{
		fake_now += ticks;
	}
	(void)object;
	critical_depth++;
}

static jmp_buf fatal_jump;
static const char *fatal_what;
void kernel_fatal(const char *what) { fatal_what = what; longjmp(fatal_jump, 1); }

static int failures;
#define CHECK(cond) do { if(!(cond)) { printf("FAIL line %d: %s\n", __LINE__, #cond); failures++; } } while(0)

static void reset(void)
{
	console.notify_value = 0U;
	console.notify_pending = false;
	last_woken = NULL;
	wakes = 0;
	isr_after_ticks = 0U;
	fake_now = 1000U;
}

int main(void)
{
	uint32_t bits;

	//from_isr before the wait: sets the bit, wakes the task's own object, wait returns at once
	reset();
	notify_task_setbit_from_isr(&console, 0x01U);
	CHECK(console.notify_pending && (console.notify_value == 0x01U));
	CHECK((last_woken == &console) && (wakes == 1));
	CHECK(critical_depth == 0);
	bits = 0U;
	CHECK(notify_task_wait(1000U, &bits));
	CHECK(bits == 0x01U);
	CHECK(fake_now == 1000U);	//didn't sleep
	CHECK(!console.notify_pending && (console.notify_value == 0U));	//read and cleared

	//bits from a task and from the interrupt add up until the task reads them
	reset();
	notify_task_setbit(&console, 0x04U);
	notify_task_setbit_from_isr(&console, 0x01U);
	notify_task_setbit_from_isr(&console, 0x01U);
	CHECK(notify_task_wait(0U, &bits));
	CHECK(bits == 0x05U);

	//a notification with no bits still counts
	reset();
	notify_task_setbit_from_isr(&console, 0U);
	bits = 0xFFU;
	CHECK(notify_task_wait(1000U, &bits));
	CHECK(bits == 0U);

	//the interrupt comes while the task sleeps: it wakes when the byte arrives, not at the timeout
	reset();
	isr_after_ticks = 30U;
	isr_bit = 0x01U;
	CHECK(notify_task_wait(1000U, &bits));
	CHECK(bits == 0x01U);
	CHECK(fake_now == 1030U);
	CHECK(last_woken == &console);

	//no interrupt: false after the full timeout, value left alone, nothing pending afterwards
	reset();
	bits = 0xABU;
	CHECK(!notify_task_wait(1000U, &bits));
	CHECK(bits == 0xABU);
	CHECK(fake_now == 2000U);
	CHECK(!console.notify_pending);

	//an interrupt that comes after the timeout doesn't count for this wait, but for the next one
	reset();
	isr_after_ticks = 1500U;
	isr_bit = 0x01U;
	CHECK(!notify_task_wait(1000U, &bits));
	isr_after_ticks = 0U;
	notify_task_setbit_from_isr(&console, 0x01U);
	CHECK(notify_task_wait(0U, &bits) && (bits == 0x01U));

	//every call left the critical section balanced
	CHECK(critical_depth == 0);
	CHECK(critical_misuse == 0);

	//a NULL task is a bug in the caller
	reset();
	fatal_what = NULL;
	if(setjmp(fatal_jump) == 0)
	{
		notify_task_setbit_from_isr(NULL, 0x01U);
	}
	CHECK(fatal_what != NULL);
	CHECK(wakes == 0);

	printf(failures ? "%d failure(s)\n" : "notification tests passed\n", failures);
	return failures ? 1 : 0;
}
