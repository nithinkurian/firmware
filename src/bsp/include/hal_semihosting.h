#ifndef HAL_SEMIHOSTING_H
#define HAL_SEMIHOSTING_H

/*
 * Output through the debugger (Arm semihosting), as a driver (driver.h). Used when LOG_OUT=semi.
 * h7: each write executes BKPT 0xAB; the core halts, OpenOCD reads the bytes from memory, prints
 * them and resumes the core. pc: stdout.
 * Implemented in src/bsp/h7/hal_semihosting.c and src/bsp/pc/hal_semihosting.c.
 *
 *   init     checks a debugger is attached (DHCSR.C_DEBUGEN), then opens the debugger's console
 *            (SYS_OPEN ":tt"). Without a debugger it fails with DRIVER_ERR_HW instead of
 *            executing BKPT, which would end in a HardFault.
 *   write    SYS_WRITE: a whole buffer per call, so lines never mix. Slow (the core stops for
 *            every call, ~1 ms per line with an ST-LINK) and any task or handler may call it.
 *   ioctl    DRIVER_IOCTL_FLUSH: nothing to do, nothing is buffered
 *   start, stop, deinit, read   nothing / not supported
 *
 * OpenOCD must have semihosting enabled (flash.gdb does it for LOG_OUT=semi builds) and keep
 * running: a BKPT nobody answers leaves the core halted at the first log line.
 *
 * Docs: docs/design/drivers.md; docs/guides/flashing_and_debugging.md "Where output goes";
 *       Arm "Semihosting for AArch32 and AArch64" (SYS_OPEN 0x01, SYS_WRITE 0x05);
 *       ARMv7-M ARM (DHCSR, BKPT).
 */

#include "driver.h"

extern driver_t hal_semihosting;

#endif // HAL_SEMIHOSTING_H
