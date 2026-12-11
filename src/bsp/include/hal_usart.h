#ifndef HAL_USART_H
#define HAL_USART_H

/*
 * The board's console output. h7: USART3 at 115200 8N1 on the ST-LINK virtual COM port
 * (/dev/ttyACM0), interrupt driven; pc: stdout. Bytes are sent unchanged (no \n to \r\n).
 * Implemented in src/bsp/h7/hal_usart.c and src/bsp/pc/hal_usart.c.
 *
 * Docs: src/README.md "4. How a log line gets out"; docs/notes/flash_debug_semihosting.md
 *       "Where output goes"; RM0433 USART chapter; UM1974 "USART communication" (virtual COM port).
 */

#include <stdint.h>

//Sets up the console port (board: USART3, its pins and its interrupt). Output sent before
//this is dropped.
void hal_usart_init(void);
//Queues length bytes and returns; waits only while the transmit buffer is full. In handlers and
//with interrupts off, sends them by polling before returning.
void hal_usart_transmit(uint8_t *buffer,uint16_t length);
//Sends everything still queued before returning; for stops (cpu_halt) where interrupts won't run
void hal_usart_flush(void);

 #endif // HAL_USART_H
