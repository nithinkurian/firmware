#ifndef HAL_USART_H
#define HAL_USART_H

/*
 * The USART/UART ports, as drivers (driver.h): one driver_t per instance, each with its own
 * transmit buffer, so several can run at once. h7: interrupt driven, 8N1, the frame and the
 * bytes unchanged (no \n to \r\n); pc: every instance writes to stdout.
 * Implemented in src/bsp/h7/drv/hal_usart.c and src/bsp/pc/drv/hal_usart.c.
 *
 *   init(config)  the USART, its pins and its interrupt priority (board); config may be NULL
 *                 for an instance that has board default pins (h7: only USART3)
 *   start         TX interrupt on; output before this is dropped (driver_write: DRIVER_ERR_STATE)
 *   write         queues the bytes and returns; waits only while the transmit buffer is full.
 *                 In handlers and with interrupts off, sends them by polling before returning.
 *                 Any task or handler may call it.
 *   ioctl         DRIVER_IOCTL_FLUSH, HAL_USART_IOCTL_GET_BAUD below
 *   stop          sends what is still queued, TX interrupt off
 *   deinit        the USART's registers back to reset (pins stay on the USART, idle high by pull-up)
 *   read          not supported yet
 *
 * hal_usart_console is the instance the board wires to the PC (h7: USART3 to the ST-LINK
 * virtual COM port, /dev/ttyACM0); the log output uses it with LOG_OUT=uart.
 *
 * Docs: docs/design/drivers.md; src/README.md "4. How a log line gets out";
 *       docs/guides/flashing_and_debugging.md "Where output goes"; RM0433 USART chapter;
 *       UM1974 "USART communication" (virtual COM port); datasheet "Alternate functions" table
 *       (which pins and AF numbers each USART can use).
 */

#include "driver.h"
#include "drv/hal_gpio.h"
#include <stdint.h>

#define HAL_USART_DEFAULT_BAUD	115200U

//One pin of a USART: port PORT_A..PORT_K (hal_gpio.h), pin 0..15, alternate function 0..15
typedef struct
{
	uint8_t port;
	uint8_t pin;
	uint8_t af;
} hal_usart_pin_t;

typedef struct
{
	hal_usart_pin_t tx;
	hal_usart_pin_t rx;
} hal_usart_pins_t;

//driver_init() config. A NULL config means HAL_USART_DEFAULT_BAUD and the board default pins.
typedef struct
{
	uint32_t baud_rate;				//bits per second, 8N1; the PC ignores it
	const hal_usart_pins_t *pins;	//NULL: the board default pins of this instance; the PC ignores it
} hal_usart_config_t;

//driver_ioctl() requests, besides DRIVER_IOCTL_FLUSH (sends everything still queued by polling)
enum
{
	HAL_USART_IOCTL_GET_BAUD = DRIVER_IOCTL_DRIVER_BASE,	//arg uint32_t *: the baud rate set by init
};

extern driver_t hal_usart1;
extern driver_t hal_usart2;
extern driver_t hal_usart3;
extern driver_t hal_uart4;
extern driver_t hal_uart5;
extern driver_t hal_usart6;
extern driver_t hal_uart7;
extern driver_t hal_uart8;

//The console port: one of the above, chosen by the board. With LOG_OUT=uart (the default) log
//lines and printf end up here.
extern driver_t *const hal_usart_console;

 #endif // HAL_USART_H
