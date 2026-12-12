/*
 * The three user LEDs of the Nucleo-144 board (LD1-LD3 on PB0, PB7, PB14), on top of the GPIO HAL.
 * The pin table below is hal_gpio's config: the only place the board's LED and button pins are
 * written down. The PC HAL gets the same table and logs the pin names. API and LED roles: led.h.
 *
 * Docs: docs/guides/console.md "LEDs" (what each LED means); UM1974 "LEDs"; MB1137 schematic.
 */

#include "led.h"
#include "drv/hal_gpio.h"
#include "hal_cpu.h"

#define LAMP_TEST_MS	300		//how long led_lamp_test() keeps all LEDs on

//The board's GPIO pins, indexed by led_t for the LEDs, so an led_t is also the hal_gpio pin index.
//The user button B1 comes after them: its falling edge (press) is logged by the GPIO HAL at
//debug level. No pull resistors: the LEDs are driven push-pull, and the button circuit on the
//board sets its idle level.
static const hal_gpio_pin_t board_pins[] =
{
	[YELLOW]    = {"YELLOW", PORT_B, 0,  HAL_GPIO_OUTPUT,      HAL_GPIO_PULL_NONE},
	[BLUE]      = {"BLUE",   PORT_B, 7,  HAL_GPIO_OUTPUT,      HAL_GPIO_PULL_NONE},
	[RED]       = {"RED",    PORT_B, 14, HAL_GPIO_OUTPUT,      HAL_GPIO_PULL_NONE},
	[LED_COUNT] = {"BUTTON", PORT_C, 13, HAL_GPIO_IRQ_FALLING, HAL_GPIO_PULL_NONE},
};

static const hal_gpio_config_t board_pins_config =
{
	.pins = board_pins,
	.count = sizeof(board_pins) / sizeof(board_pins[0]),
};

bool led_init(void)
{
	//LED pins as outputs, all off, and the user button
	return (driver_init(&hal_gpio, &board_pins_config) == DRIVER_OK) && (driver_start(&hal_gpio) == DRIVER_OK);
}

void turn_on_led(led_t led)
{
	if(led < LED_COUNT)
	{
		hal_gpio_set((uint8_t)led);
	}
}

void turn_off_led(led_t led)
{
	if(led < LED_COUNT)
	{
		hal_gpio_clear((uint8_t)led);
	}
}

void turn_off_all_leds(void)
{
	for(led_t led = 0; led < LED_COUNT; led++)
	{
		turn_off_led(led);
	}
}

//A visible flash at power-up or reset also shows when the board resets unexpectedly
void led_lamp_test(void)
{
	for(led_t led = 0; led < LED_COUNT; led++)
	{
		turn_on_led(led);
	}
	busy_delay_ms(LAMP_TEST_MS);
	turn_off_all_leds();
}
