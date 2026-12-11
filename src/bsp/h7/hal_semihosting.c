/*
 * hal_semihosting.h for the board: Arm semihosting calls made directly, without newlib's rdimon.
 * A call puts the operation number in R0 and a pointer to its arguments in R1, then executes
 * BKPT 0xAB. The debugger sees the core halt on that breakpoint, does the operation, puts the
 * result in R0 and resumes the core after the BKPT.
 *
 * Docs: docs/design/drivers.md; Arm "Semihosting for AArch32 and AArch64" (SYS_OPEN, SYS_WRITE);
 *       ARMv7-M ARM (DHCSR.C_DEBUGEN, BKPT); docs/guides/flashing_and_debugging.md.
 */
#include "hal_semihosting.h"
#include <stdint.h>

#define SYS_OPEN			0x01U	//args: name, mode, name length; returns a handle or -1
#define SYS_WRITE			0x05U	//args: handle, buffer, length; returns the bytes NOT written
#define OPEN_MODE_W			4U		//fopen "w"
#define DHCSR				(*(volatile uint32_t *)0xE000EDF0U)	//debug halting control and status
#define DHCSR_C_DEBUGEN		(1U << 0)	//set by an attached debugger

static int32_t console_handle = -1;

static int32_t semihosting_call(uint32_t operation, void *arguments)
{
	register uint32_t r0 __asm("r0") = operation;
	register void *r1 __asm("r1") = arguments;
	__asm volatile ("bkpt 0xAB" : "+r"(r0) : "r"(r1) : "memory");
	return (int32_t)r0;
}

//":tt" is the debugger's console (OpenOCD's own output)
static driver_status_t semihosting_init_op(driver_t *drv, const void *config)
{
	(void)drv;
	(void)config;
	if((DHCSR & DHCSR_C_DEBUGEN) == 0U)
	{
		return DRIVER_ERR_HW;
	}
	static const char console_name[] = ":tt";
	uint32_t arguments[3] = {(uint32_t)console_name, OPEN_MODE_W, sizeof(console_name) - 1U};
	console_handle = semihosting_call(SYS_OPEN, arguments);
	return (console_handle >= 0) ? DRIVER_OK : DRIVER_ERR_HW;
}

static driver_status_t semihosting_write_op(driver_t *drv, const void *buffer, uint32_t length, uint32_t *done)
{
	(void)drv;
	uint32_t arguments[3] = {(uint32_t)console_handle, (uint32_t)buffer, length};
	int32_t not_written = semihosting_call(SYS_WRITE, arguments);
	*done = ((not_written >= 0) && ((uint32_t)not_written <= length)) ? length - (uint32_t)not_written : 0U;
	return (*done == length) ? DRIVER_OK : DRIVER_ERR_HW;
}

//Every write has finished when it returns: nothing to flush
static driver_status_t semihosting_ioctl_op(driver_t *drv, uint32_t request, void *arg)
{
	(void)drv;
	(void)arg;
	return (request == DRIVER_IOCTL_FLUSH) ? DRIVER_OK : DRIVER_ERR_PARAM;
}

static const driver_ops_t semihosting_ops =
{
	.init  = semihosting_init_op,
	.write = semihosting_write_op,
	.ioctl = semihosting_ioctl_op,
};

DRIVER_DEFINE(hal_semihosting, "semihosting", &semihosting_ops);
