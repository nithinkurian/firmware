/*
 * GPIO HAL for the board: maps the HAL's port numbers (PORT_A..PORT_K in hal_gpio.h) to the
 * register blocks, and sets up the pins this firmware uses. The register work is done by the
 * driver in stm32h743xx_gpio_driver.c.
 *
 * Docs: RM0433 GPIO chapter (MODER, OTYPER, PUPDR, BSRR), EXTI and SYSCFG chapters (button
 *       interrupt); UM1974 "LEDs", "Push-buttons"; MB1137 schematic.
 */

#include "hal_gpio.h"
#include "stm32h743xx.h"
#include "stm32h743xx_gpio_driver.h"
#include <stddef.h>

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
	gpio_pin_write(get_gpio_port_from_number(port_number),pin_number,GPIO_PIN_SET);
}

void hal_gpio_clear_pin(uint8_t port_number,uint16_t pin_number)
{
	gpio_pin_write(get_gpio_port_from_number(port_number),pin_number,GPIO_PIN_RESET);
}

bool hal_gpio_pin_read(uint8_t port_number,uint16_t pin_number)
{
	return gpio_pin_read(get_gpio_port_from_number(port_number),pin_number);
}

void hal_gpio_init(void)
{
	//LEDs PB0, PB7, PB14: push-pull outputs, no pull resistor (the pin always drives the line)
	GPIO_Handle_t gpio_handle;
	gpio_handle.pGPIOx = GPIOB;
	gpio_handle.gpio_pin_config.gpio_pin_mode = GPIO_MODE_OUT;
	gpio_handle.gpio_pin_config.gpio_pin_speed = GPIO_OP_SPEED_FAST;
	gpio_handle.gpio_pin_config.gpio_pin_op_type = GPIO_OP_TYPE_PP;
	gpio_handle.gpio_pin_config.gpio_pin_pupd_control = GPIO_PIN_NO_PUPD;
	gpio_handle.gpio_pin_config.gpio_pin_number = 0;
	gpio_init(&gpio_handle);
	gpio_handle.gpio_pin_config.gpio_pin_number = 7;
	gpio_init(&gpio_handle);
	gpio_handle.gpio_pin_config.gpio_pin_number = 14;
	gpio_init(&gpio_handle);

	//Start with all LEDs off
	hal_gpio_clear_pin(PORT_B,0);
	hal_gpio_clear_pin(PORT_B,7);
	hal_gpio_clear_pin(PORT_B,14);

	//User button B1 on PC13: interrupt on the falling edge (EXTI line 13, handled by
	//EXTI15_10_IRQHandler in the GPIO driver, which logs it at debug level).
	//No internal pull resistor: the button circuit on the board sets the idle level.
	gpio_handle.pGPIOx = GPIOC;
	gpio_handle.gpio_pin_config.gpio_pin_number = 13;
	gpio_handle.gpio_pin_config.gpio_pin_mode = GPIO_MODE_IT_FT;
	gpio_handle.gpio_pin_config.gpio_pin_pupd_control = GPIO_PIN_NO_PUPD;
	gpio_init(&gpio_handle);
	gpio_irq_interrupt_config(IRQ_NO_EXTI15_10,ENABLE);
	gpio_irq_priorityconfig(IRQ_NO_EXTI15_10,NVIC_IRQ_PRIORITY15);
}
