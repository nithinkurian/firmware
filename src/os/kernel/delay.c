/*
 * Delays (rtos_delay_ms, rtos_delay_tick, rtos_delay_until_ms): a wait on no object, so only the
 * timeout ends it. The task sleeps; other tasks run (unlike busy_delay_ms in hal_cpu.h, which spins).
 * API: rtos.h.
 *
 * Docs: kernel.h (kernel_timeout_t); docs/design/custom_rtos.md "Timeouts and the tick wrap".
 */

#include "kernel.h"

//Waits on NULL, which port_wake() never wakes. The loop is still needed: port_wait may return early
//(pthread spurious wake-up), and kernel_wait only returns false once the full time has passed.
static void delay_until(const kernel_timeout_t *timeout)
{
	port_enter_critical();
	while(kernel_wait(NULL, timeout))
	{
	}
	port_exit_critical();
}

void rtos_delay_tick(uint32_t tick_count)
{
	kernel_timeout_t timeout;
	kernel_timeout_start(&timeout, get_rtos_tick_count(), tick_count);
	delay_until(&timeout);
}

void rtos_delay_ms(uint32_t ms)
{
	rtos_delay_tick(kernel_ms_to_ticks(ms));
}

//Counts from the previous wake time, not from now, so the period doesn't drift with the time the
//task spent running. If the task is already late, it returns at once.
void rtos_delay_until_ms(uint32_t *previous_wake_time,uint32_t ms)
{
	kernel_timeout_t timeout;
	kernel_timeout_start(&timeout, *previous_wake_time, kernel_ms_to_ticks(ms));
	*previous_wake_time += timeout.ticks;	//the next call measures from this wake time
	delay_until(&timeout);
}