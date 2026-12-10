#ifndef HAL_GPIO_H
#define HAL_GPIO_H

/*
 * Pin-level GPIO for the application (led.c). A pin is named by port number and pin number,
 * e.g. PORT_B, 7 = PB7, so common code needs no register addresses.
 * h7: GPIOA..GPIOK; pc: LED changes are logged instead.
 */

#include <stdint.h>
#include <stdbool.h>

#define PORT_A  0
#define PORT_B  1
#define PORT_C  2
#define PORT_D  3
#define PORT_E  4
#define PORT_F  5
#define PORT_G  6
#define PORT_H  7
#define PORT_I  8
#define PORT_J  9
#define PORT_K  10

//Output high / low
void hal_gpio_set_pin(uint8_t port_number,uint16_t pin_number);
void hal_gpio_clear_pin(uint8_t port_number,uint16_t pin_number);
//Input level, true = high
bool hal_gpio_pin_read(uint8_t port_number,uint16_t pin_number);
//Configures the board's LED and button pins
void hal_gpio_init(void);

 #endif // HAL_GPIO_H
