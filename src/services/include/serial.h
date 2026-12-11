#ifndef SERIAL_H
#define SERIAL_H

/*
 * Application access to the console port. Log lines don't come through here: they go
 * log_write -> write() -> _write (syscalls.c) -> hal_usart_transmit.
 * Implemented in src/services/serial.c.
 *
 * Docs: src/README.md "4. How a log line gets out"; docs/notes/flash_debug_semihosting.md
 *       "Where output goes".
 */

#include <stdint.h>

//Sets up the console port (USART3 on the board, nothing on the PC). Call once from main();
//log lines before this are dropped on the board.
void serial_init();
//Raw bytes, sent unchanged: add your own "\r\n". Queued for the TX interrupt (see hal_usart_transmit).
void serial_transmit(uint8_t *buffer,uint16_t length);

#endif // SERIAL_H
