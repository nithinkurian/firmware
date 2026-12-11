/*
 * GPIO HAL for the board: maps the HAL's port numbers (PORT_A..PORT_K in hal_gpio.h) to the
 * register blocks, and sets up the pins this firmware uses as the driver hal_gpio (driver.h).
 * The register work is done by the driver in stm32h743xx_gpio_driver.c.
 *
 * Docs: docs/design/drivers.md; RM0433 GPIO chapter (MODER, OTYPER, PUPDR, BSRR), EXTI and SYSCFG chapters (button
 *       interrupt); UM1974 "LEDs", "Push-buttons"; MB1137 schematic.
 */

#include "hal_gpio.h"
#include "stm32h743xx.h"
#include "stm32h743xx_gpio_driver.h"
#include <stddef.h>

#define BUTTON_PIN	13	//user button B1 on PC13, EXTI line 13

//LD1-LD3, push-pull outputs
static const uint8_t led_pins[] = {0, 7, 14};

//Indexed by PORT_A..PORT_K: each GPIOx is the base address of that port's registers
static GPIO_RegDef_t * const gpio_ports[] =
{
	GPIOA, GPIOB, GPIOC, GPIOD, GPIOE, GPIOF, GPIOG, GPIOH, GPIOI, GPIOJ, GPIOK,
};

//NULL for a port number past PORT_K; the driver functions don't check, so callers pass PORT_x constants
static GPIO_RegDef_t * get_gpio_port_from_number(uint8_t port_number)
{
	if(port_number < sizeof(gpio_ports) / sizeof(gpio_ports[0]))
	{
		return gpio_ports[port_number];
	}
	return NULL;
}

//The driver writes BSRR: one store sets or clears the pin, no read-modify-write of ODR
void hal_gpio_set_pin(uint8_t port_number,uint16_t pin_number)
{
	if(driver_is_running(&hal_gpio))
	{
		gpio_pin_write(get_gpio_port_from_number(port_number),pin_number,GPIO_PIN_SET);
	}
}

void hal_gpio_clear_pin(uint8_t port_number,uint16_t pin_number)
{
	if(driver_is_running(&hal_gpio))
	{
		gpio_pin_write(get_gpio_port_from_number(port_number),pin_number,GPIO_PIN_RESET);
	}
}

bool hal_gpio_pin_read(uint8_t port_number,uint16_t pin_number)
{
	return driver_is_running(&hal_gpio) && gpio_pin_read(get_gpio_port_from_number(port_number),pin_number);
}

static void leds_off(void)
{
	for(size_t i = 0; i < sizeof(led_pins); i++)
	{
		gpio_pin_write(GPIOB,led_pins[i],GPIO_PIN_RESET);
	}
}

static driver_status_t gpio_init_op(driver_t *drv, const void *config)
{
	(void)drv;
	(void)config;
	//LEDs: push-pull outputs, no pull resistor (the pin always drives the line). ODR is written
	//before MODER switches the pin to output, so the LEDs start off without a flash.
	GPIO_Handle_t gpio_handle;
	gpio_peri_clk_control(GPIOB,ENABLE);
	leds_off();
	gpio_handle.pGPIOx = GPIOB;
	gpio_handle.gpio_pin_config.gpio_pin_mode = GPIO_MODE_OUT;
	gpio_handle.gpio_pin_config.gpio_pin_speed = GPIO_OP_SPEED_FAST;
	gpio_handle.gpio_pin_config.gpio_pin_op_type = GPIO_OP_TYPE_PP;
	gpio_handle.gpio_pin_config.gpio_pin_pupd_control = GPIO_PIN_NO_PUPD;
	for(size_t i = 0; i < sizeof(led_pins); i++)
	{
		gpio_handle.gpio_pin_config.gpio_pin_number = led_pins[i];
		gpio_init(&gpio_handle);
	}

	//User button: interrupt on the falling edge, handled by EXTI15_10_IRQHandler in the GPIO
	//driver, which logs it at debug level. The NVIC line stays off until start.
	//No internal pull resistor: the button circuit on the board sets the idle level.
	gpio_handle.pGPIOx = GPIOC;
	gpio_handle.gpio_pin_config.gpio_pin_number = BUTTON_PIN;
	gpio_handle.gpio_pin_config.gpio_pin_mode = GPIO_MODE_IT_FT;
	gpio_handle.gpio_pin_config.gpio_pin_pupd_control = GPIO_PIN_NO_PUPD;
	gpio_init(&gpio_handle);
	gpio_irq_priorityconfig(IRQ_NO_EXTI15_10,NVIC_IRQ_PRIORITY15);
	return DRIVER_OK;
}

static driver_status_t gpio_start_op(driver_t *drv)
{
	(void)drv;
	gpio_irq_interrupt_config(IRQ_NO_EXTI15_10,ENABLE);
	return DRIVER_OK;
}

static driver_status_t gpio_stop_op(driver_t *drv)
{
	(void)drv;
	gpio_irq_interrupt_config(IRQ_NO_EXTI15_10,DISABLE);
	leds_off();
	return DRIVER_OK;
}

//Only the pins used here go back to reset (analog, no pull); a port reset in RCC would also
//reset other users of ports B and C (MCO2 on PC9)
static driver_status_t gpio_deinit_op(driver_t *drv)
{
	(void)drv;
	CLEAR_BIT(EXTI->CPUIMR1,BUTTON_PIN);
	CLEAR_BIT(EXTI->FTSR1,BUTTON_PIN);
	GPIO_Handle_t gpio_handle;
	gpio_handle.gpio_pin_config.gpio_pin_mode = GPIO_MODE_ANALOG;
	gpio_handle.gpio_pin_config.gpio_pin_pupd_control = GPIO_PIN_NO_PUPD;
	gpio_handle.pGPIOx = GPIOB;
	for(size_t i = 0; i < sizeof(led_pins); i++)
	{
		gpio_handle.gpio_pin_config.gpio_pin_number = led_pins[i];
		gpio_init(&gpio_handle);
	}
	gpio_handle.pGPIOx = GPIOC;
	gpio_handle.gpio_pin_config.gpio_pin_number = BUTTON_PIN;
	gpio_init(&gpio_handle);
	return DRIVER_OK;
}

static const driver_ops_t gpio_ops =
{
	.init   = gpio_init_op,
	.start  = gpio_start_op,
	.stop   = gpio_stop_op,
	.deinit = gpio_deinit_op,
};

DRIVER_DEFINE(hal_gpio, "gpio", &gpio_ops);
