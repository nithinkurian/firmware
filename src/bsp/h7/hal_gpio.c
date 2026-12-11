/*
 * GPIO HAL for the board (hal_gpio.h): the driver hal_gpio sets up the pins in its config table,
 * owns their EXTI interrupts and logs each edge with the pin's name. Port numbers PORT_A..PORT_K
 * map to the register blocks here; the register work is done by ll_gpio.c and ll_nvic.h.
 *
 * Docs: docs/design/drivers.md; RM0433 GPIO chapter (MODER, OTYPER, PUPDR, BSRR), EXTI and SYSCFG
 *       chapters (interrupt pins); PM0253 NVIC.
 */

#include "hal_gpio.h"
#include "stm32h743xx.h"
#include "ll_gpio.h"
#include "ll_nvic.h"
#include "log.h"
#include <stddef.h>

#define EXTI_IRQ_PRIORITY	NVIC_IRQ_PRIORITY15	//lowest: an edge only logs a line

//Indexed by PORT_A..PORT_K: each GPIOx is the base address of that port's registers
static GPIO_RegDef_t * const gpio_ports[] =
{
	GPIOA, GPIOB, GPIOC, GPIOD, GPIOE, GPIOF, GPIOG, GPIOH, GPIOI, GPIOJ, GPIOK,
};

static const hal_gpio_config_t *pins_config;	//set by init, cleared by deinit

static GPIO_RegDef_t *port_of(const hal_gpio_pin_t *pin)
{
	return gpio_ports[pin->port];
}

static bool is_irq(const hal_gpio_pin_t *pin)
{
	return pin->mode >= HAL_GPIO_IRQ_FALLING;
}

//The pin at index, if the driver runs and has one there
static const hal_gpio_pin_t *running_pin(uint8_t index)
{
	if(!driver_is_running(&hal_gpio) || (pins_config == NULL) || (index >= pins_config->count))
	{
		return NULL;
	}
	return &pins_config->pins[index];
}

//The driver writes BSRR: one store sets or clears the pin, no read-modify-write of ODR
void hal_gpio_set(uint8_t index)
{
	const hal_gpio_pin_t *pin = running_pin(index);
	if((pin != NULL) && (pin->mode == HAL_GPIO_OUTPUT))
	{
		ll_gpio_pin_write(port_of(pin), pin->pin, true);
	}
}

void hal_gpio_clear(uint8_t index)
{
	const hal_gpio_pin_t *pin = running_pin(index);
	if((pin != NULL) && (pin->mode == HAL_GPIO_OUTPUT))
	{
		ll_gpio_pin_write(port_of(pin), pin->pin, false);
	}
}

bool hal_gpio_read(uint8_t index)
{
	const hal_gpio_pin_t *pin = running_pin(index);
	return (pin != NULL) && ll_gpio_pin_read(port_of(pin), pin->pin);
}

static void outputs_low(void)
{
	for(uint8_t i = 0; i < pins_config->count; i++)
	{
		const hal_gpio_pin_t *pin = &pins_config->pins[i];
		if(pin->mode == HAL_GPIO_OUTPUT)
		{
			ll_gpio_pin_write(port_of(pin), pin->pin, false);
		}
	}
}

//Enables or disables the NVIC interrupt of every interrupt pin (lines 5-9 and 10-15 share one)
static void exti_irqs(bool enable)
{
	for(uint8_t i = 0; i < pins_config->count; i++)
	{
		const hal_gpio_pin_t *pin = &pins_config->pins[i];
		if(is_irq(pin))
		{
			uint8_t irq = ll_exti_irq_number(pin->pin);
			if(enable)
			{
				ll_nvic_enable(irq);
			}
			else
			{
				ll_nvic_disable(irq);
			}
		}
	}
}

static driver_status_t gpio_init_op(driver_t *drv, const void *config)
{
	(void)drv;
	const hal_gpio_config_t *gpio_config = config;
	if(!hal_gpio_config_valid(gpio_config))
	{
		return DRIVER_ERR_PARAM;
	}
	pins_config = gpio_config;

	static const uint8_t pupd[] = {
		[HAL_GPIO_PULL_NONE] = GPIO_PIN_NO_PUPD,
		[HAL_GPIO_PULL_UP]   = GPIO_PIN_PU,
		[HAL_GPIO_PULL_DOWN] = GPIO_PIN_PD,
	};
	static const uint8_t moder[] = {
		[HAL_GPIO_OUTPUT]      = GPIO_MODE_OUT,
		[HAL_GPIO_INPUT]       = GPIO_MODE_IN,
		[HAL_GPIO_IRQ_FALLING] = GPIO_MODE_IT_FT,
		[HAL_GPIO_IRQ_RISING]  = GPIO_MODE_IT_RT,
		[HAL_GPIO_IRQ_BOTH]    = GPIO_MODE_IT_RFT,
	};
	for(uint8_t i = 0; i < gpio_config->count; i++)
	{
		const hal_gpio_pin_t *pin = &gpio_config->pins[i];
		GPIO_Handle_t handle = {
			.pGPIOx = port_of(pin),
			.gpio_pin_config = {
				.gpio_pin_number = pin->pin,
				.gpio_pin_mode = moder[pin->mode],
				.gpio_pin_speed = GPIO_OP_SPEED_FAST,
				.gpio_pin_pupd_control = pupd[pin->pull],
				.gpio_pin_op_type = GPIO_OP_TYPE_PP,
			},
		};
		//An output is set low before MODER makes it an output, so it starts without a glitch
		if(pin->mode == HAL_GPIO_OUTPUT)
		{
			ll_gpio_clock_enable(handle.pGPIOx);
			ll_gpio_pin_write(handle.pGPIOx, pin->pin, false);
		}
		ll_gpio_init(&handle);
		if(is_irq(pin))
		{
			ll_nvic_set_priority(ll_exti_irq_number(pin->pin), EXTI_IRQ_PRIORITY);
		}
	}
	return DRIVER_OK;
}

static driver_status_t gpio_start_op(driver_t *drv)
{
	(void)drv;
	exti_irqs(true);
	return DRIVER_OK;
}

static driver_status_t gpio_stop_op(driver_t *drv)
{
	(void)drv;
	exti_irqs(false);
	outputs_low();
	return DRIVER_OK;
}

//Only the configured pins go back to reset (analog, no pull); a port reset in RCC would also
//reset the other users of the port (USART3 on port D, MCO2 on PC9, SWO on PB3)
static driver_status_t gpio_deinit_op(driver_t *drv)
{
	(void)drv;
	if(pins_config == NULL)
	{
		return DRIVER_OK;	//deinit after a failed init: nothing was configured
	}
	exti_irqs(false);
	for(uint8_t i = 0; i < pins_config->count; i++)
	{
		const hal_gpio_pin_t *pin = &pins_config->pins[i];
		if(is_irq(pin))
		{
			ll_exti_disable(pin->pin);
		}
		GPIO_Handle_t handle = {
			.pGPIOx = port_of(pin),
			.gpio_pin_config = {
				.gpio_pin_number = pin->pin,
				.gpio_pin_mode = GPIO_MODE_ANALOG,
				.gpio_pin_pupd_control = GPIO_PIN_NO_PUPD,
			},
		};
		ll_gpio_init(&handle);
	}
	pins_config = NULL;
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

//EXTI interrupts. Every line is cleared, also one that no configured pin owns, otherwise its
//interrupt would re-enter at once, forever. Lines 5-9 and 10-15 share one interrupt each.
static void exti_handle_lines(uint8_t first, uint8_t last)
{
	uint32_t pending = ll_exti_pending();
	for(uint8_t line = first; line <= last; line++)
	{
		if(pending & (1UL << line))
		{
			ll_exti_clear(line);
			const char *name = "?";
			for(uint8_t i = 0; (pins_config != NULL) && (i < pins_config->count); i++)
			{
				if(is_irq(&pins_config->pins[i]) && (pins_config->pins[i].pin == line))
				{
					name = pins_config->pins[i].name;
				}
			}
			LOG_DBG("gpio", "%s edge (EXTI line %u)", name, (unsigned)line);
		}
	}
}

void EXTI0_IRQHandler(void)     { exti_handle_lines(0, 0); }
void EXTI1_IRQHandler(void)     { exti_handle_lines(1, 1); }
void EXTI2_IRQHandler(void)     { exti_handle_lines(2, 2); }
void EXTI3_IRQHandler(void)     { exti_handle_lines(3, 3); }
void EXTI4_IRQHandler(void)     { exti_handle_lines(4, 4); }
void EXTI9_5_IRQHandler(void)   { exti_handle_lines(5, 9); }
void EXTI15_10_IRQHandler(void) { exti_handle_lines(10, 15); }
