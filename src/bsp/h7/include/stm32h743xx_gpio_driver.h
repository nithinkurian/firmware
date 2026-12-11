#ifndef STM32H743XX_GPIO_DRIVER_H
#define STM32H743XX_GPIO_DRIVER_H

/*
 * Register-level GPIO driver for the STM32H743, written from the reference manual (no ST HAL).
 * Fill a GPIO_Handle_t (port + pin configuration) and call gpio_init(); the GPIO_* values below
 * are the field values to choose from. Used by hal_gpio.c (LEDs, button) and hal_usart.c (UART pins).
 * Pin modes GPIO_MODE_IT_* are not register values: gpio_init() turns them into an input plus an
 * EXTI line (falling/rising/both edges).
 *
 * Docs: RM0433 GPIO chapter (MODER, OTYPER, OSPEEDR, PUPDR, AFRL/AFRH, IDR, ODR, BSRR), EXTI and
 *       SYSCFG chapters (EXTICR: which port drives an EXTI line); Datasheet "Alternate functions"
 *       table (which AF number is which peripheral on each pin).
 */

#include <stdint.h>
#include "stm32h743xx.h"


/*
 * Configuration structure for GPIO
 */
typedef struct
{
    uint8_t gpio_pin_number;        //Possible values from @GPIO_PIN_NUMBERS
    uint8_t gpio_pin_mode;          //Possible values from @GPIO_PIN_MODES
    uint8_t gpio_pin_speed;         //Possible values from @GPIO_PIN_SPEEDS
    uint8_t gpio_pin_pupd_control;  //Possible values from @GPIO_PIN_PULL_UP_DOWN_SETTINGS
    uint8_t gpio_pin_op_type;       //Possible values from @GPIO_PIN_OUTPUT_TYPES
    uint8_t gpio_pin_alt_fun_mode;  //Possible values from @GPIO_PIN_ALTERNATE_FUNCTIONS
} GPIO_PinConfig_t;

/*
 * GPIO pin handle
 */
typedef struct
{
    GPIO_RegDef_t *pGPIOx;
    GPIO_PinConfig_t gpio_pin_config;
} GPIO_Handle_t;

/*
 * @GPIO_PIN_NUMBERS
 * GPIO pin possible pin numbers
 */
#define GPIO_NUMBER_0           0
#define GPIO_NUMBER_1           1
#define GPIO_NUMBER_2           2
#define GPIO_NUMBER_3           3
#define GPIO_NUMBER_4           4
#define GPIO_NUMBER_5           5
#define GPIO_NUMBER_6           6
#define GPIO_NUMBER_7           7
#define GPIO_NUMBER_8           8
#define GPIO_NUMBER_9           9
#define GPIO_NUMBER_10          10
#define GPIO_NUMBER_11          11
#define GPIO_NUMBER_12          12
#define GPIO_NUMBER_13          13
#define GPIO_NUMBER_14          14
#define GPIO_NUMBER_15          15

/*
 * @GPIO_PIN_MODES
 * GPIO pin possible pin modes
 */
//0-3 are the MODER field values
#define GPIO_MODE_IN 	        0
#define GPIO_MODE_OUT	        1
#define GPIO_MODE_ALTFN	   	    2	//pin driven by a peripheral, see gpio_pin_alt_fun_mode
#define GPIO_MODE_ANALOG        3 //RESET STATE
//4-6 are this driver's own: input + EXTI interrupt on the falling, rising or both edges
#define GPIO_MODE_IT_FT         4
#define GPIO_MODE_IT_RT         5
#define GPIO_MODE_IT_RFT        6

/*
 * @GPIO_PIN_SPEEDS
 * GPIO pin possible output speeds
 */
//OSPEEDR: faster edges for higher frequencies, at the cost of more noise and current
#define GPIO_OP_SPEED_LOW       0
#define GPIO_OP_SPEED_MEDIUM    1
#define GPIO_OP_SPEED_FAST      2
#define GPIO_OP_SPEED_HIGH      3

/*
 * @GPIO_PIN_PULL_UP_DOWN_SETTINGS
 * GPIO pin possible push up pull down settings
 */
#define GPIO_PIN_NO_PUPD        0
#define GPIO_PIN_PU             1	//internal pull-up (~40 kOhm)
#define GPIO_PIN_PD             2	//internal pull-down

/*
 * @GPIO_PIN_OUTPUT_TYPES
 * GPIO pin possible output types
 */
#define GPIO_OP_TYPE_PP         0 //RESET STATE, push-pull: drives high and low
#define GPIO_OP_TYPE_OD         1 //open drain: drives low only, needs a pull-up (I2C)

/*
 * @GPIO_PIN_ALTERNATE_FUNCTIONS
 * AFR value for GPIO_MODE_ALTFN. Which peripheral each number means differs per pin: see the
 * datasheet's alternate function table (e.g. PD8/PD9 AF7 = USART3).
 */
#define GPIO_ALT_FN_0           0
#define GPIO_ALT_FN_1           1
#define GPIO_ALT_FN_2           2
#define GPIO_ALT_FN_3           3
#define GPIO_ALT_FN_4           4
#define GPIO_ALT_FN_5           5
#define GPIO_ALT_FN_6           6
#define GPIO_ALT_FN_7           7
#define GPIO_ALT_FN_8           8
#define GPIO_ALT_FN_9           9
#define GPIO_ALT_FN_10          10
#define GPIO_ALT_FN_11          11
#define GPIO_ALT_FN_12          12
#define GPIO_ALT_FN_13          13
#define GPIO_ALT_FN_14          14
#define GPIO_ALT_FN_15          15

/*****************************GPIO APIs******************************/
//Details of each function are above its definition in stm32h743xx_gpio_driver.c.
//p_gpiox is GPIOA..GPIOK; none of these check for NULL.

/*
 * peripheral clock setup
 */
//Port clock on (ENABLE) or off (DISABLE); a port ignores register writes while its clock is off
void gpio_peri_clk_control(GPIO_RegDef_t *p_gpiox, uint8_t en_or_di);

/*
 * Init and deinit
 */
//Configures one pin as described by handle (and its EXTI line for GPIO_MODE_IT_*); turns the
//port clock on itself
void gpio_init(GPIO_Handle_t *handle);
//Puts every register of the port back to its reset value (RCC peripheral reset)
void gpio_deinit(GPIO_RegDef_t *p_gpiox);

/*
 * read write
 */
//Input level of one pin: 1 high, 0 low
uint8_t gpio_pin_read(GPIO_RegDef_t *p_gpiox,uint8_t pin_number);
//All 16 input levels, bit n = pin n
uint16_t gpio_port_read(GPIO_RegDef_t *p_gpiox);
//pin_value GPIO_PIN_SET or GPIO_PIN_RESET; one BSRR write, safe against interrupts
void gpio_pin_write(GPIO_RegDef_t *p_gpiox,uint8_t pin_number,uint8_t pin_value);
//All 16 outputs at once
void gpio_port_write(GPIO_RegDef_t *p_gpiox,uint16_t port_value);
//Inverts one output (read-modify-write of ODR, not interrupt-safe)
void gpio_pin_toggle(GPIO_RegDef_t *p_gpiox,uint8_t pin_number);

/*
 * interrupt
 */
//NVIC side of an interrupt: irq_number is IRQ_NO_* (stm32h743xx.h), not a pin number
void gpio_irq_interrupt_config(uint8_t irq_number,uint8_t en_or_di);
//irq_priority 0 (most urgent) .. 15 (NVIC_IRQ_PRIORITY*)
void gpio_irq_priorityconfig(uint8_t irq_number,uint32_t irq_priority);
//Called from an EXTI handler: clears the pending flag of EXTI line pin_number
void gpio_irq_handling(uint8_t pin_number);


#endif // STM32H743XX_GPIO_DRIVER_H
