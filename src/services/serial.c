/*
 * serial.h: a thin layer so the application doesn't include a HAL header. serial_init() is
 * called once from main() (USART3 on the board, stdout on the PC).
 *
 * Docs: src/bsp/include/hal_usart.h; docs/design/drivers.md; docs/guides/logs.md "UART tool"
 *       (reading the port on the PC).
 */
#include "serial.h"
#include "hal_usart.h"

bool serial_init(void)
{
	const hal_usart_config_t config = { .baud_rate = HAL_USART_DEFAULT_BAUD };
	return (driver_init(&hal_usart_console, &config) == DRIVER_OK) &&
	       (driver_start(&hal_usart_console) == DRIVER_OK);
}

void serial_transmit(const uint8_t *buffer,uint16_t length)
{
	(void)driver_write(&hal_usart_console, buffer, length, NULL);	//before serial_init: dropped
}
