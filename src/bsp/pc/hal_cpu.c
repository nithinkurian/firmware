#include "hal_cpu.h"
#include <stdlib.h>
#include <time.h>

void disable_interrupt()
{
}

void enable_interrupt()
{
}

uint32_t get_interrupt_nesting(void)
{
	return 0;
}

void busy_delay_ms(uint32_t ms)
{
	struct timespec delay = { .tv_sec = ms / 1000, .tv_nsec = (long)(ms % 1000) * 1000000L };
	nanosleep(&delay, NULL);
}

//Log lines are written straight to stdout with write(), nothing is buffered
void cpu_halt(void)
{
	exit(1);
}
