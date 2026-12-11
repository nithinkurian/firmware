#ifndef HAL_USART_H
#define HAL_USART_H

/*
 * The USART/UART ports, as drivers (driver.h): one driver_t per instance, each with its own
 * transmit and receive buffers, so several can run at once. h7: interrupt driven with the 16-byte hardware
 * FIFOs (about 8 bytes per TX interrupt), or by DMA (tx_dma, rx_dma), 8N1, the frame and the bytes unchanged (no \n to \r\n);
 * pc: every instance writes to stdout and reads stdin.
 * Implemented in src/bsp/h7/drv/hal_usart.c and src/bsp/pc/drv/hal_usart.c.
 *
 *   init(config)  the USART, its pins and its interrupt priority (board); config may be NULL
 *                 for an instance that has board default pins and buffer (h7: only USART3)
 *   start         interrupts on; output before this is dropped (driver_write: DRIVER_ERR_STATE)
 *   write         queues the bytes and returns; waits only while the transmit buffer is full,
 *                 at most write_timeout_ms (then DRIVER_ERR_TIMEOUT, done = bytes queued).
 *                 In handlers and with interrupts off, sends them by polling before returning.
 *                 Any task or handler may call it.
 *   read          the bytes received so far, up to length; waits for the first one at most
 *                 read_timeout_ms (0: never waits, done = 0 when nothing came). To sleep until
 *                 bytes come instead, set on_receive and wake the reading task from it. Works in handlers
 *                 and with interrupts off too (it empties the RX FIFO itself). DRIVER_ERR_UNSUPPORTED
 *                 for an instance without a receive buffer.
 *   ioctl         DRIVER_IOCTL_FLUSH, HAL_USART_IOCTL_* below
 *   stop          sends what is still queued (until the last bit is out), TX interrupt off
 *   deinit        the USART's registers back to reset (pins stay on the USART, idle high by pull-up)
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

#define HAL_USART_DEFAULT_PRIORITY	14U		//NVIC priority: above SysTick/PendSV (15) of the custom RTOS
#define HAL_USART_MIN_BUFFER		16U		//smallest tx_buffer_size and rx_buffer_size

/*
 * driver_init() config. Every field's 0 / NULL means its default, so a zeroed struct (or a NULL
 * config) is HAL_USART_DEFAULT_BAUD, oversampling by 16, the board default pins and buffer,
 * priority 14, a write that waits until everything is queued and a read that never waits; set
 * only what differs:
 *   hal_usart_config_t cfg = { .baud_rate = 921600, .pins = &my_pins, .tx_buffer = buf, .tx_buffer_size = sizeof buf };
 * The PC uses only baud_rate (for GET_BAUD).
 *
 * Baud rate limits (h7, 64 MHz kernel clock): BRR = 64 MHz / baud (by 16) or 2 * 64 MHz / baud (by 8)
 * must be 16..65535, so 977 bit/s to 4 Mbit/s by 16 and 1954 bit/s to 8 Mbit/s by 8. By 8 samples
 * each bit 8 times instead of 16, so it tolerates less clock difference and noise.
 */
typedef struct
{
	uint32_t baud_rate;				//bits per second, 8N1; 0 = HAL_USART_DEFAULT_BAUD
	const hal_usart_pins_t *pins;	//NULL = the board default pins of this instance (h7: only USART3)
	uint8_t *tx_buffer;				//transmit ring, owned by the caller; NULL = the instance's default
									//buffer (h7: only USART3, 1 KB); must stay valid until deinit
	uint32_t tx_buffer_size;		//power of two, >= HAL_USART_MIN_BUFFER; ignored when tx_buffer is NULL
	uint8_t irq_priority;			//NVIC priority 1..15 (15 least urgent); 0 = HAL_USART_DEFAULT_PRIORITY
	uint32_t write_timeout_ms;		//how long write waits for room in a full ring; 0 = until everything is queued
	uint8_t *rx_buffer;				//receive ring, owned by the caller; NULL = the instance's default
									//(h7: only USART3, 256 bytes), or no receive when it has none:
									//received bytes are then dropped (rx_dropped)
	uint32_t rx_buffer_size;		//power of two, >= HAL_USART_MIN_BUFFER; ignored when rx_buffer is NULL
	uint32_t read_timeout_ms;		//how long read waits for the first byte; 0 = returns at once
	//Called from the USART interrupt (pc: the stdin reader thread) after it stored new bytes in
	//the receive ring, with on_receive_arg; NULL = none. Interrupt context: keep it short and use
	//only interrupt-safe calls, e.g. notify_task_setbit_from_isr() to wake a task that then reads.
	//With FreeRTOS the instance's irq_priority must then be 5..15 (the default 14 is).
	void (*on_receive)(void *arg);
	void *on_receive_arg;
	bool oversampling_8;			//true: oversampling by 8, for baud rates above 4 Mbit/s
	//true: transmit by DMA (h7: only USART3, DMA1 stream 0), so the CPU doesn't copy each byte
	//into the TX FIFO; the transmit ring must then be outside the DTCM and ITCM, which the DMA
	//can't reach (DRIVER_ERR_PARAM otherwise). Handlers and critical sections still send by
	//polling. The pc ignores it. Docs: docs/design/dma.md
	bool tx_dma;
	//true: receive by DMA (h7: only USART3, DMA1 stream 1, circular into the receive ring, which
	//must exist, be outside the DTCM and ITCM, and be at most 32 KB). When the ring is full the
	//oldest unread bytes are overwritten (counted in rx_dropped), not the newest dropped.
	//The pc ignores it.
	bool rx_dma;
} hal_usart_config_t;

//Counters since init or HAL_USART_IOCTL_CLEAR_ERRORS. A byte with a framing, noise or parity
//error is still stored (the counter says something was wrong); one that finds the receive ring
//full, or an instance without one, is dropped.
typedef struct
{
	uint32_t overrun;		//ORE: a byte arrived before the previous one was read
	uint32_t framing;		//FE: no stop bit where expected (wrong baud rate, line break)
	uint32_t noise;			//NE: the samples of a bit disagreed
	uint32_t parity;		//PE: never with 8N1, counted for completeness
	uint32_t rx_dropped;	//bytes received with no room in the receive ring (read too slow) or no ring;
							//rx_dma: unread bytes overwritten by newer ones
} hal_usart_errors_t;

//driver_ioctl() requests, besides DRIVER_IOCTL_FLUSH (sends everything still queued by polling,
//and returns when the last byte is on the line, not just in the TX FIFO)
enum
{
	HAL_USART_IOCTL_GET_BAUD = DRIVER_IOCTL_DRIVER_BASE,	//arg uint32_t *: the baud rate set by init
	HAL_USART_IOCTL_GET_ERRORS,		//arg hal_usart_errors_t *: the counters, read with interrupts off
	HAL_USART_IOCTL_CLEAR_ERRORS,	//arg unused: all counters back to 0
	HAL_USART_IOCTL_RX_AVAILABLE,	//arg uint32_t *: bytes received and not read yet
	HAL_USART_IOCTL_DMA,			//arg uint32_t *: HAL_USART_DMA_TX and/or _RX, the directions that use
									//DMA now (set in the config, and no DMA transfer error since,
									//which turns it off); pc: 0
};
#define HAL_USART_DMA_TX	(1U << 0)
#define HAL_USART_DMA_RX	(1U << 1)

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
