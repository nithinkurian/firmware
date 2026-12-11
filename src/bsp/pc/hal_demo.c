/*
 * The PC has no Cortex-M faults, clock outputs or FPU register file to check: every demo is skipped
 * except the FPU one, which still exercises the task switching with a float across a delay.
 * Interface: hal_demo.h.
 *
 * Docs: docs/guides/demos.md; src/bsp/h7/hal_demo.c for what the board versions do.
 */

#include "hal_demo.h"
#include "rtos.h"

//Board-only demos: false makes demo.c log "not supported" and carry on
bool hal_demo_fault_undefined_instruction(void)
{
	return false;
}

bool hal_demo_fault_invalid_state(void)
{
	return false;
}

bool hal_demo_fault_divide_by_zero(void)
{
	return false;
}

bool hal_demo_mco2_output(void)
{
	return false;
}

//A float in memory across a task switch; the compiler picks the registers, so S16 isn't tested
bool hal_demo_fpu_check(float value)
{
	volatile float held = value;
	rtos_delay_ms(1);
	return held == value;
}
