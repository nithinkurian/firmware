#ifndef LL_GPIO_H
#define LL_GPIO_H

/*
 * Low-level GPIO and EXTI helpers for the STM32H743, written from the reference manual (no ST HAL).
 * No state and no lifecycle: each call does its register work and returns. The drivers in
 * hal_*.c own the pins and the lifecycle (hal_gpio.c: pins from its config; hal_usart.c and
 * hal_swo.c: their own pins; hal_demo.c: MCO2).
 *
 * Fill a GPIO_Handle_t (port + pin configuration) and call ll_gpio_init(); the GPIO_* values below
 * are the field values to choose from. Pin modes GPIO_MODE_IT_* are not register values:
 * ll_gpio_init() turns them into an input plus an EXTI line (falling/rising/both edges). The NVIC
 * side of an EXTI interrupt is ll_nvic.h.
 *
 * Docs: RM0433 GPIO chapter (MODER, OTYPER, OSPEEDR, PUPDR, AFRL/AFRH, IDR, BSRR), EXTI and
 *       SYSCFG chapters (EXTICR: which port drives an EXTI line); Datasheet "Alternate functions"
 *       table (which AF number is which peripheral on each pin); docs/design/drivers.md "Layers".
 */

#include <stdbool.h>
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

//0-3 are the MODER field values
#define GPIO_MODE_IN            0
#define GPIO_MODE_OUT           1
#define GPIO_MODE_ALTFN         2   //pin driven by a peripheral, see gpio_pin_alt_fun_mode
#define GPIO_MODE_ANALOG        3   //reset state
//4-6 are this file's own: input + EXTI interrupt on the falling, rising or both edges
#define GPIO_MODE_IT_FT         4
#define GPIO_MODE_IT_RT         5
#define GPIO_MODE_IT_RFT        6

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

//None of these check their arguments: port is GPIOA..GPIOK, pin and line 0..15.

//Port clock on (RCC_AHB4ENR); a port ignores register writes while its clock is off.
//ll_gpio_init() does it itself; call it first only to write a pin before configuring it.
void ll_gpio_clock_enable(GPIO_RegDef_t *port);
//Configures one pin as described by handle (and its EXTI line for GPIO_MODE_IT_*)
void ll_gpio_init(const GPIO_Handle_t *handle);
//Input level of one pin: true = high
bool ll_gpio_pin_read(GPIO_RegDef_t *port, uint8_t pin);
//Drives an output pin high (true) or low; one BSRR write, safe against interrupts
void ll_gpio_pin_write(GPIO_RegDef_t *port, uint8_t pin, bool high);

//EXTI line = pin number: line n is pin n of whichever port SYSCFG_EXTICR selected.
//Masks the line's interrupt and clears its edge selection
void ll_exti_disable(uint8_t line);
//Pending lines, bit n = line n (CPUPR1)
uint32_t ll_exti_pending(void);
//Clears one line's pending flag, so its interrupt doesn't fire again at once
void ll_exti_clear(uint8_t line);
//The NVIC interrupt of a line: lines 0-4 have one each, 5-9 and 10-15 share one
uint8_t ll_exti_irq_number(uint8_t line);

#endif // LL_GPIO_H
