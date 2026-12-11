/*
 * serial.h: a thin layer so the application doesn't include a HAL header. serial_init() is
 * called once from main() (USART3 on the board, nothing on the PC).
 *
 * Docs: src/bsp/include/hal_usart.h; readme.md "UART tool" (reading the port on the PC).
 */
#include "serial.h"
#include "hal_usart.h"

void serial_init()
{
	hal_usart_init();
}

void serial_transmit(uint8_t *buffer,uint16_t length)
{
	hal_usart_transmit(buffer,length);
}
