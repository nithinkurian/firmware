#ifndef GPIO_PINS_H
#define GPIO_PINS_H

/*
 * Pin setup for the STM32H743, written from the reference manual (no ST HAL). Not a driver and
 * not part of the HAL interface: a helper for the board code that needs pins in a given mode,
 * shared because the register order matters (see gpio_pin_init) and shouldn't be copied:
 *   drv/hal_gpio.c   the pins in its config table (it also sets up their EXTI lines)
 *   drv/hal_usart.c  PD8/PD9 for USART3
 *   drv/hal_swo.c    PB3 for SWO
 *   hal_demo.c       PC9 for MCO2
 * No state: each call does its register work and returns. Whoever calls it owns the pin.
 *
 * Fill a GPIO_Handle_t (port + pin configuration) and call gpio_pin_init(); the GPIO_* values
 * below are the field values to choose from.
 *
 * Docs: RM0433 GPIO chapter (MODER, OTYPER, OSPEEDR, PUPDR, AFRL/AFRH), RCC chapter (AHB4ENR);
 *       Datasheet "Alternate functions" table (which AF number is which peripheral on each pin);
 *       src/services/drivers.md "Layers".
 */

#include <stdint.h>
#include "stm32h743xx.h"

typedef struct
{
    uint8_t gpio_pin_number;        //0..15
    uint8_t gpio_pin_mode;          //GPIO_MODE_*
    uint8_t gpio_pin_speed;         //GPIO_OP_SPEED_* (outputs and alternate functions)
    uint8_t gpio_pin_pupd_control;  //GPIO_PIN_NO_PUPD, GPIO_PIN_PU, GPIO_PIN_PD
    uint8_t gpio_pin_op_type;       //GPIO_OP_TYPE_* (outputs and alternate functions)
    uint8_t gpio_pin_alt_fun_mode;  //0..15 for GPIO_MODE_ALTFN: AF number from the datasheet table
} GPIO_PinConfig_t;

typedef struct
{
    GPIO_RegDef_t *pGPIOx;          //GPIOA..GPIOK
    GPIO_PinConfig_t gpio_pin_config;
} GPIO_Handle_t;

//The MODER field values
#define GPIO_MODE_IN            0
#define GPIO_MODE_OUT           1
#define GPIO_MODE_ALTFN         2   //pin driven by a peripheral, see gpio_pin_alt_fun_mode
#define GPIO_MODE_ANALOG        3   //reset state

//OSPEEDR: faster edges for higher frequencies, at the cost of more noise and current
#define GPIO_OP_SPEED_LOW       0
#define GPIO_OP_SPEED_MEDIUM    1
#define GPIO_OP_SPEED_FAST      2
#define GPIO_OP_SPEED_HIGH      3

#define GPIO_PIN_NO_PUPD        0
#define GPIO_PIN_PU             1   //internal pull-up (~40 kOhm)
#define GPIO_PIN_PD             2   //internal pull-down

#define GPIO_OP_TYPE_PP         0   //reset state, push-pull: drives high and low
#define GPIO_OP_TYPE_OD         1   //open drain: drives low only, needs a pull-up (I2C)

//Neither checks its arguments: port is GPIOA..GPIOK, pin 0..15.

//Port clock on (RCC_AHB4ENR); a port ignores register writes while its clock is off.
//gpio_pin_init() does it itself; call it first only to write a pin before configuring it.
void gpio_port_clock_enable(GPIO_RegDef_t *port);
//Configures one pin as described by handle
void gpio_pin_init(const GPIO_Handle_t *handle);

#endif // GPIO_PINS_H
