#ifndef HAL_USART_H
#define HAL_USART_H


#include <stdint.h>
//#include <stdbool.h>


void hal_usart_init(void);
void hal_usart_transmit(uint8_t *buffer,uint16_t length);
void hal_usart_flush(void);

 #endif // HAL_USART_H