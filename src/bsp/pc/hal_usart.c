#include "hal_usart.h"
#include <unistd.h>

//stdout needs no setup
void hal_usart_init(void)
{
}

//Same path as log_write (unbuffered write to stdout), so raw serial output and log lines stay in order
void hal_usart_transmit(uint8_t *buffer,uint16_t length)
{
    ssize_t written = write(STDOUT_FILENO, buffer, length);
    (void)written;	//nowhere to report a failed write to
}

//write() has already handed everything to the OS
void hal_usart_flush(void)
{
}
