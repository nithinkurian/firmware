
#include "hal_gpio.h"
#include "stm32h743xx.h"
#include "stm32h743xx_gpio_driver.h"
#include "stm32h743xx_usart_driver.h"
#include <stdbool.h>
#include <stddef.h>
#include <string.h>




USART_Handle_t usart3_handle;
static bool usart3_ready = false;

//USART3 on PD8 (TX) / PD9 (RX), AF7: the ST-LINK virtual COM port on the Nucleo-144.
//The USART is enabled before the pins are switched to it, so TX is already idle (high) when it
//reaches the pin. Muxing first lets the line drop low for a moment, and the PC side reads that
//as a start bit: a garbage byte before the first message.
void hal_usart_init(void)
{
    usart3_handle.pUSARTx = USART3;

    usart3_handle.usart_config.usart_mode = USART_MODE_TXRX;
    usart3_handle.usart_config.usart_baud_rate = USART_STD_BAUD_115200;
    usart3_handle.usart_config.usart_parity_control = USART_PARITY_DISABLE;
    usart3_handle.usart_config.usart_word_length = USART_8_BIT_DATA;
    usart3_handle.usart_config.usart_stop_bit_count = USART_1_STOP_BIT;
    usart3_handle.usart_config.usart_hw_flow_control = USART_HW_FLOW_CTRL_NONE;
    usart_init(&usart3_handle);

    GPIO_Handle_t gpio_handle;
    gpio_handle.pGPIOx = GPIOD;

    gpio_handle.gpio_pin_config.gpio_pin_mode = GPIO_MODE_ALTFN;
    //pull-up keeps the lines at the UART idle level whenever nothing drives them
    gpio_handle.gpio_pin_config.gpio_pin_pupd_control = GPIO_PIN_PU;
    gpio_handle.gpio_pin_config.gpio_pin_speed = GPIO_OP_SPEED_HIGH;
    gpio_handle.gpio_pin_config.gpio_pin_op_type = GPIO_OP_TYPE_PP;
    gpio_handle.gpio_pin_config.gpio_pin_alt_fun_mode = GPIO_ALT_FN_7;

    gpio_handle.gpio_pin_config.gpio_pin_number = 8;
    gpio_init(&gpio_handle);
    gpio_handle.gpio_pin_config.gpio_pin_number = 9;
    gpio_init(&gpio_handle);

    usart3_ready = true;

}

//Retargets printf (newlib _write in syscalls.c) to USART3, the ST-LINK virtual COM port.
//Output before hal_usart_init() is dropped: TXE never sets while the peripheral is unclocked.
//Bytes are sent unchanged; strings end lines with "\r\n" themselves.
int __io_putchar(int ch)
{
    if(usart3_ready)
    {
        uint8_t c = (uint8_t)ch;
        usart_send_data(&usart3_handle,&c,1);
    }
    return ch;
}

//The board's console UART (USART3 here); common code doesn't need to know which instance it is
void hal_usart_transmit(uint8_t *buffer,uint16_t length)
{
    usart_send_data(&usart3_handle,buffer,length);
}