#ifndef HAL_GPIO_H
#define HAL_GPIO_H

/*
 * Pin-level GPIO for the application (led.c). A pin is named by port number and pin number,
 * e.g. PORT_B, 7 = PB7, so code above the HAL needs no register addresses.
 * Implemented in src/bsp/h7/hal_gpio.c (GPIOA..GPIOK) and src/bsp/pc/hal_gpio.c (logs LED changes).
 *
 * Docs: RM0433 GPIO chapter; UM1974 "LEDs" and "Push-buttons" (which pins the board uses).
 */

#include <stdint.h>
#include <stdbool.h>

//Port numbers for the port_number arguments (GPIOA..GPIOK)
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

//Drive an output pin high / low (pin_number 0..15). PC: logs the LED change instead.
void hal_gpio_set_pin(uint8_t port_number,uint16_t pin_number);
void hal_gpio_clear_pin(uint8_t port_number,uint16_t pin_number);
//Input level, true = high. PC: always false.
bool hal_gpio_pin_read(uint8_t port_number,uint16_t pin_number);
//Configures the board's LED pins (outputs, off) and the user button (falling-edge interrupt).
//Called once by led_init().
void hal_gpio_init(void);

 #endif // HAL_GPIO_H
