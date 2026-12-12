/*
 * Nucleo user LEDs (LD1-LD3 on PB0, PB7, PB14), the user button, and the bench 16-LED bank.
 * The pin table below is hal_gpio's config. Indices: 0..2 YELLOW/BLUE/RED (led_t), 3 BUTTON,
 * 4..19 bench bits 0..15 (bench_leds.h). The PC HAL logs the same pin names.
 *
 * Docs: docs/guides/console.md "LEDs"; docs/guides/bench_station.md; UM1974; MB1137 schematic.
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
	/* Bench morpho bank (docs/guides/bench_station.md); indices 4..19 = bits 0..15 */
	{"B0",  PORT_E, 1,  HAL_GPIO_OUTPUT, HAL_GPIO_PULL_NONE},
	{"B1",  PORT_E, 3,  HAL_GPIO_OUTPUT, HAL_GPIO_PULL_NONE},
	{"B2",  PORT_E, 4,  HAL_GPIO_OUTPUT, HAL_GPIO_PULL_NONE},
	{"B3",  PORT_E, 5,  HAL_GPIO_OUTPUT, HAL_GPIO_PULL_NONE},
	{"B4",  PORT_E, 6,  HAL_GPIO_OUTPUT, HAL_GPIO_PULL_NONE},
	{"B5",  PORT_G, 0,  HAL_GPIO_OUTPUT, HAL_GPIO_PULL_NONE},
	{"B6",  PORT_G, 1,  HAL_GPIO_OUTPUT, HAL_GPIO_PULL_NONE},
	{"B7",  PORT_G, 2,  HAL_GPIO_OUTPUT, HAL_GPIO_PULL_NONE},
	{"B8",  PORT_G, 3,  HAL_GPIO_OUTPUT, HAL_GPIO_PULL_NONE},
	{"B9",  PORT_G, 8,  HAL_GPIO_OUTPUT, HAL_GPIO_PULL_NONE},
	{"B10", PORT_G, 10, HAL_GPIO_OUTPUT, HAL_GPIO_PULL_NONE},
	{"B11", PORT_G, 12, HAL_GPIO_OUTPUT, HAL_GPIO_PULL_NONE},
	{"B12", PORT_G, 13, HAL_GPIO_OUTPUT, HAL_GPIO_PULL_NONE},
	{"B13", PORT_G, 15, HAL_GPIO_OUTPUT, HAL_GPIO_PULL_NONE},
	{"B14", PORT_F, 6,  HAL_GPIO_OUTPUT, HAL_GPIO_PULL_NONE},
	{"B15", PORT_F, 11, HAL_GPIO_OUTPUT, HAL_GPIO_PULL_NONE},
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
