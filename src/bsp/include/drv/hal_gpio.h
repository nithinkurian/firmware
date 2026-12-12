#ifndef HAL_GPIO_H
#define HAL_GPIO_H

/*
 * GPIO pins as one driver (driver.h), hal_gpio. The pins it owns come from its config: a table
 * of hal_gpio_pin_t, each with a name, port, pin number, mode and pull. After init, a pin is
 * addressed by its index in that table, so code above the HAL needs no port or register names
 * and can't touch a pin it didn't configure.
 * Implemented in src/bsp/h7/hal_gpio.c (GPIOA..GPIOK, EXTI) and src/bsp/pc/hal_gpio.c (logs).
 *
 *   init     config required: configure every pin (outputs low), interrupt pins on their EXTI line
 *   start    the EXTI interrupts of the interrupt pins on
 *   stop     those interrupts off, outputs low
 *   deinit   the pins back to their reset state (analog)
 *   read, write, ioctl   not used: a pin is one bit, not a byte stream, so the typed functions
 *                        below set, clear and read it
 *
 * An edge on an interrupt pin is logged at debug level with the pin's name ("gpio : BUTTON edge").
 * The pin functions do nothing (reads return false) unless hal_gpio is RUNNING, or for an index
 * outside the table or a pin of the wrong kind.
 *
 * Docs: src/services/drivers.md; src/bsp/h7/board.md "Pins used"; RM0433 GPIO
 *       and EXTI chapters.
 */

#include "driver.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

//Port numbers for hal_gpio_pin_t.port (GPIOA..GPIOK)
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

#define HAL_GPIO_MAX_PINS	32U	/* status LEDs + button + bench 16-LED bank */

typedef enum
{
	HAL_GPIO_OUTPUT,		//push-pull, starts low
	HAL_GPIO_INPUT,
	HAL_GPIO_IRQ_FALLING,	//input with an interrupt on the falling edge
	HAL_GPIO_IRQ_RISING,
	HAL_GPIO_IRQ_BOTH,
} hal_gpio_mode_t;

typedef enum
{
	HAL_GPIO_PULL_NONE,		//the circuit on the board sets the level
	HAL_GPIO_PULL_UP,
	HAL_GPIO_PULL_DOWN,
} hal_gpio_pull_t;

typedef struct
{
	const char *name;		//for log lines: "YELLOW", "BUTTON"
	uint8_t port;			//PORT_A..PORT_K
	uint8_t pin;			//0..15; also the EXTI line, so two interrupt pins need different numbers
	hal_gpio_mode_t mode;
	hal_gpio_pull_t pull;
} hal_gpio_pin_t;

//The driver keeps the pins pointer: the table must stay valid while the driver is initialized
//(a static const table). driver_init fails with DRIVER_ERR_PARAM for a NULL config, an empty or
//too long table, a port, pin, mode or pull out of range, or two interrupt pins on one EXTI line.
typedef struct
{
	const hal_gpio_pin_t *pins;
	uint8_t count;			//1..HAL_GPIO_MAX_PINS
} hal_gpio_config_t;

extern driver_t hal_gpio;

//The checks driver_init does, shared by both boards' init: true if config is usable
static inline bool hal_gpio_config_valid(const hal_gpio_config_t *config)
{
	if((config == NULL) || (config->pins == NULL) || (config->count == 0U) || (config->count > HAL_GPIO_MAX_PINS))
	{
		return false;
	}
	uint32_t irq_lines = 0;
	for(uint8_t i = 0; i < config->count; i++)
	{
		const hal_gpio_pin_t *pin = &config->pins[i];
		if((pin->port > PORT_K) || (pin->pin > 15U) || (pin->mode > HAL_GPIO_IRQ_BOTH) || (pin->pull > HAL_GPIO_PULL_DOWN))
		{
			return false;
		}
		if(pin->mode >= HAL_GPIO_IRQ_FALLING)
		{
			if(irq_lines & (1UL << pin->pin))
			{
				return false;
			}
			irq_lines |= 1UL << pin->pin;
		}
	}
	return true;
}

//Drive output pin index high / low. PC: logs "<name> on" / "<name> off".
void hal_gpio_set(uint8_t index);
void hal_gpio_clear(uint8_t index);
//Input level of pin index, true = high (an output reads its pin too). PC: always false.
bool hal_gpio_read(uint8_t index);

#endif // HAL_GPIO_H
