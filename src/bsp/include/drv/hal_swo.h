#ifndef HAL_SWO_H
#define HAL_SWO_H

/*
 * Output on the SWO pin through ITM stimulus port 0, as a driver (driver.h). Used when
 * LOG_OUT=swo. h7: PB3 (TRACESWO), UART (NRZ) encoding at HAL_SWO_DEFAULT_BAUD, read by the
 * ST-LINK and passed on by OpenOCD; the PC side decodes the ITM packets (scripts/swo.py).
 * pc: stdout.
 * Implemented in src/bsp/h7/hal_swo.c and src/bsp/pc/hal_swo.c.
 *
 *   init(config)  trace clocks (DBGMCU), PB3, the SWO unit's prescaler and protocol, the trace
 *                 funnel and the ITM; config may be NULL
 *   start         ITM port 0 on
 *   write         one byte per ITM write, interrupts off for the whole buffer so lines never mix
 *                 (~5 us per byte at 2 MHz: an 80 character line keeps them off ~0.4 ms).
 *                 Fails with DRIVER_ERR_TIMEOUT if the ITM stops taking bytes (trace switched
 *                 off by the debugger). Any task or handler may call it.
 *   ioctl         DRIVER_IOCTL_FLUSH (waits until the ITM has taken the last byte),
 *                 HAL_SWO_IOCTL_GET_BAUD
 *   stop          ITM port 0 off
 *   deinit        ITM off, PB3 back to analog
 *
 * Unlike semihosting, SWO never stops the core and works without a debugger (nobody reads it
 * then). It needs no debugger answer per line, so it is much faster.
 *
 * Docs: src/services/drivers.md; docs/guides/console.md "SWO console"; RM0433 "Debug infrastructure"
 *       (DBGMCU_CR, SWO, SWTF); ARMv7-M ARM (ITM, DEMCR.TRCENA); UM1974 (SWO on PB3).
 */

#include "driver.h"
#include <stdint.h>

#define HAL_SWO_DEFAULT_BAUD	2000000U	//the most the Nucleo's ST-LINK/V2-1 can read

//driver_init() config; NULL gives HAL_SWO_DEFAULT_BAUD
typedef struct
{
	uint32_t baud_rate;		//SWO pin rate in bits per second; must divide the CPU clock
} hal_swo_config_t;

enum
{
	HAL_SWO_IOCTL_GET_BAUD = DRIVER_IOCTL_DRIVER_BASE,	//arg uint32_t *: the rate set by init
};

extern driver_t hal_swo;

#endif // HAL_SWO_H
