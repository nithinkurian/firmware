#ifndef SERIAL_H
#define SERIAL_H

/*
 * Application access to the console port. Log lines don't come through here: they go
 * log_write -> write() -> _write (syscalls.c) -> driver_write(&hal_usart_console).
 * Implemented in src/services/serial.c.
 *
 * Docs: src/README.md "4. How a log line gets out"; docs/guides/flashing_and_debugging.md
 *       "Where output goes".
 */

#include <stdbool.h>
#include <stdint.h>

//Initializes and starts the console port (USART3 at 115200 on the board, stdout on the PC).
//Call once from main(); log lines before this are dropped on the board. false if it failed.
bool serial_init(void);
//Raw bytes, sent unchanged: add your own "\r\n". Queued for the TX interrupt (see hal_usart.h).
void serial_transmit(const uint8_t *buffer,uint16_t length);

#endif // SERIAL_H
