#ifndef HAL_USART_H
#define HAL_USART_H

/*
 * The board's console output, as a driver (driver.h). h7: USART3 8N1 on the ST-LINK virtual
 * COM port (/dev/ttyACM0), interrupt driven; pc: stdout. Bytes are sent unchanged (no \n to \r\n).
 * Implemented in src/bsp/h7/hal_usart.c and src/bsp/pc/hal_usart.c.
 *
 *   init(config)  USART3, its pins and its interrupt priority (board); config may be NULL
 *   start         TX interrupt on; output before this is dropped (driver_write: DRIVER_ERR_STATE)
 *   write         queues the bytes and returns; waits only while the transmit buffer is full.
 *                 In handlers and with interrupts off, sends them by polling before returning.
 *                 Any task or handler may call it.
 *   ioctl         HAL_USART_IOCTL_* below
 *   stop          sends what is still queued, TX interrupt off
 *   deinit        USART3 registers back to reset (pins stay on the USART, idle high by pull-up)
 *   read          not supported yet
 *
 * Docs: docs/design/drivers.md; src/README.md "4. How a log line gets out";
 *       docs/guides/flashing_and_debugging.md "Where output goes"; RM0433 USART chapter;
 *       UM1974 "USART communication" (virtual COM port).
 */

#include "driver.h"
#include <stdint.h>

#define HAL_USART_DEFAULT_BAUD	115200U

//driver_init() config; NULL gives HAL_USART_DEFAULT_BAUD
typedef struct
{
	uint32_t baud_rate;		//bits per second, 8N1; the PC ignores it
} hal_usart_config_t;

//driver_ioctl() requests
enum
{
	HAL_USART_IOCTL_FLUSH = 1,	//arg unused: sends everything still queued before returning,
								//by polling; for stops (cpu_halt) where interrupts won't run
	HAL_USART_IOCTL_GET_BAUD,	//arg uint32_t *: the baud rate set by init
};

//The console port. Also the target of newlib's _write (syscalls.c), so printf and log_write
//on the board end up here.
extern driver_t hal_usart_console;

 #endif // HAL_USART_H
