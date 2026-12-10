#ifndef SERIAL_H
#define SERIAL_H

/*
 * Application access to the console port. Log lines don't come through here: they go
 * log_write -> write() -> _write (syscalls.c) -> hal_usart_transmit.
 */

#include <stdint.h>

void serial_init();
//Raw bytes, sent unchanged: add your own "\r\n"
void serial_transmit(uint8_t *buffer,uint16_t length);

#endif // SERIAL_H
