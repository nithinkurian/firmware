/*
 * hal_cpu.h on the PC. There are no interrupts to mask: the pthread backend's critical section is
 * its own mutex (port_enter_critical), so these are empty. The board-only functions (SysTick,
 * exception priorities, task stack frames) aren't needed by the pthread backend and aren't here.
 *
 * Docs: src/bsp/include/hal_cpu.h; src/os/pthread/task_scheduler.c (the PC critical section).
 */

#include "hal_cpu.h"
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

//No interrupts on the host: nothing to mask
void disable_interrupt(void)
{
}

void enable_interrupt(void)
{
}

//Always 0: only the custom RTOS's port_wait() checks this, and it isn't built for the PC
uint32_t get_interrupt_nesting(void)
{
	return 0;
}

//Sleeps instead of spinning: the thread gives up the host CPU for that time
void busy_delay_ms(uint32_t ms)
{
	struct timespec delay = { .tv_sec = ms / 1000, .tv_nsec = (long)(ms % 1000) * 1000000L };
	nanosleep(&delay, NULL);
}

//The board stops forever; here the process exits with status 1, so scripts and CI see the failure.
//Log lines are written straight to stdout with write(), nothing is buffered, so nothing is lost.
void cpu_halt(void)
{
	exit(1);
}

#define HAL_RESET_ENV	"FIRMWARE_RESET"	//read by hal_reset_cause() in hal_board.c

//exec replaces the whole process, every thread included, with a fresh copy of the same program;
//open files (stdin, stdout) stay. HAL_RESET_ENV tells hal_reset_cause() in the new copy why it
//started. Only if exec fails does this return to exit(1).
void cpu_reset(void)
{
	static char program[] = "firmware";
	char *const argv[] = { program, NULL };
	setenv(HAL_RESET_ENV, "1", 1);
	execv("/proc/self/exe", argv);
	exit(1);
}
