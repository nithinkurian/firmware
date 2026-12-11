/*
 * GPIO HAL for the board (drv/hal_gpio.h): the driver hal_gpio sets up the pins in its config
 * table, owns their EXTI interrupts and logs each edge with the pin's name. Port numbers
 * PORT_A..PORT_K map to the register blocks here. Pin setup is shared with the other drivers
 * (gpio_pins.c); reading, writing and the EXTI lines are only done here.
 *
 * Docs: docs/design/drivers.md; RM0433 GPIO chapter (IDR, BSRR), EXTI chapter (FTSR1, RTSR1,
 *       CPUIMR1, CPUPR1), SYSCFG chapter (EXTICR: which port drives an EXTI line); PM0253 NVIC.
 */

#include "drv/hal_gpio.h"
#include "stm32h743xx.h"
#include "gpio_pins.h"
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

//BSRR sets or clears just that pin in one write, so it is safe against an interrupt changing
//another pin of the same port (a read-modify-write of ODR is not)
static void pin_write(const hal_gpio_pin_t *pin, bool high)
{
	port_of(pin)->BSRR = high ? (1UL << pin->pin) : (1UL << (pin->pin + 16U));
}

//EXTI line n is pin n of whichever port SYSCFG_EXTICR selected. Lines 0-4 have one NVIC
//interrupt each, 5-9 and 10-15 share one.
static uint8_t exti_irq_number(uint8_t line)
{
	if(line <= 4U)
	{
		return (uint8_t)(IRQ_NO_EXTI0 + line);
	}
	return (line <= 9U) ? IRQ_NO_EXTI9_5 : IRQ_NO_EXTI15_10;
}

//Edge selection (FTSR1/RTSR1), port select (SYSCFG_EXTICR, 4 bits per line) and unmask (CPUIMR1)
static void exti_setup(const hal_gpio_pin_t *pin)
{
	uint8_t line = pin->pin;
	bool falling = (pin->mode == HAL_GPIO_IRQ_FALLING) || (pin->mode == HAL_GPIO_IRQ_BOTH);
	bool rising  = (pin->mode == HAL_GPIO_IRQ_RISING) || (pin->mode == HAL_GPIO_IRQ_BOTH);
	WRITE_REG(EXTI->FTSR1, line, falling ? 1U : 0U, 0x1);
	WRITE_REG(EXTI->RTSR1, line, rising ? 1U : 0U, 0x1);

	SYSCFG_PERI_CLK_EN();
	WRITE_REG(SYSCFG->EXTICR[line / 4], 4 * (line % 4), GPIO_PORT_INDEX(port_of(pin)), 0xF);

	SET_BIT(EXTI->CPUIMR1, line);
}

static void exti_disable(uint8_t line)
{
	CLEAR_BIT(EXTI->CPUIMR1, line);
	CLEAR_BIT(EXTI->FTSR1, line);
	CLEAR_BIT(EXTI->RTSR1, line);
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

void hal_gpio_set(uint8_t index)
{
	const hal_gpio_pin_t *pin = running_pin(index);
	if((pin != NULL) && (pin->mode == HAL_GPIO_OUTPUT))
	{
		pin_write(pin, true);
	}
}

void hal_gpio_clear(uint8_t index)
{
	const hal_gpio_pin_t *pin = running_pin(index);
	if((pin != NULL) && (pin->mode == HAL_GPIO_OUTPUT))
	{
		pin_write(pin, false);
	}
}

bool hal_gpio_read(uint8_t index)
{
	const hal_gpio_pin_t *pin = running_pin(index);
	return (pin != NULL) && (((port_of(pin)->IDR >> pin->pin) & 1U) != 0U);
}

static void outputs_low(void)
{
	for(uint8_t i = 0; i < pins_config->count; i++)
	{
		const hal_gpio_pin_t *pin = &pins_config->pins[i];
		if(pin->mode == HAL_GPIO_OUTPUT)
		{
			pin_write(pin, false);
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
			uint8_t irq = exti_irq_number(pin->pin);
			if(enable)
			{
				nvic_enable_irq(irq);
			}
			else
			{
				nvic_disable_irq(irq);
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
	for(uint8_t i = 0; i < gpio_config->count; i++)
	{
		const hal_gpio_pin_t *pin = &gpio_config->pins[i];
		GPIO_Handle_t handle = {
			.pGPIOx = port_of(pin),
			.gpio_pin_config = {
				.gpio_pin_number = pin->pin,
				.gpio_pin_mode = (pin->mode == HAL_GPIO_OUTPUT) ? GPIO_MODE_OUT : GPIO_MODE_IN,
				.gpio_pin_speed = GPIO_OP_SPEED_FAST,
				.gpio_pin_pupd_control = pupd[pin->pull],
				.gpio_pin_op_type = GPIO_OP_TYPE_PP,
			},
		};
		//An output is set low before MODER makes it an output, so it starts without a glitch
		if(pin->mode == HAL_GPIO_OUTPUT)
		{
			gpio_port_clock_enable(handle.pGPIOx);
			pin_write(pin, false);
		}
		gpio_pin_init(&handle);
		if(is_irq(pin))
		{
			exti_setup(pin);
			nvic_set_priority(exti_irq_number(pin->pin), EXTI_IRQ_PRIORITY);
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
			exti_disable(pin->pin);
		}
		GPIO_Handle_t handle = {
			.pGPIOx = port_of(pin),
			.gpio_pin_config = {
				.gpio_pin_number = pin->pin,
				.gpio_pin_mode = GPIO_MODE_ANALOG,
				.gpio_pin_pupd_control = GPIO_PIN_NO_PUPD,
			},
		};
		gpio_pin_init(&handle);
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
	uint32_t pending = EXTI->CPUPR1;
	for(uint8_t line = first; line <= last; line++)
	{
		if(pending & (1UL << line))
		{
			//Write-1-to-clear: a plain write. SET_BIT (|=) would write back every pending bit
			//it read and clear the other lines' interrupts too.
			EXTI->CPUPR1 = 1UL << line;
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
