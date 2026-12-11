/*
 * The three user LEDs of the Nucleo-144 board (LD1-LD3 on PB0, PB7, PB14), on top of the GPIO HAL.
 * The same port/pin numbers reach the PC HAL, which only logs them. API and LED roles: led.h.
 *
 * Docs: docs/guides/logs.md "LEDs" (what each LED means); UM1974 "LEDs"; MB1137 schematic.
 */

#include "led.h"
#include "hal_gpio.h"
#include "hal_cpu.h"

#define LAMP_TEST_MS	300		//how long led_lamp_test() keeps all LEDs on

//Where one LED is wired: hal_gpio.h port number and pin number
typedef struct
{
	uint8_t port;
	uint16_t pin;
} led_pin_t;

//Indexed by led_t
static const led_pin_t led_pins[LED_COUNT] =
{
	[YELLOW] = {PORT_B, 0},
	[BLUE]   = {PORT_B, 7},
	[RED]    = {PORT_B, 14},
};

bool led_init(void)
{
	//LED pins as outputs, all off, and the user button
	return (driver_init(&hal_gpio, NULL) == DRIVER_OK) && (driver_start(&hal_gpio) == DRIVER_OK);
}

void turn_on_led(led_t led)
{
	if(led < LED_COUNT)
	{
		hal_gpio_set_pin(led_pins[led].port, led_pins[led].pin);
	}
}

void turn_off_led(led_t led)
{
	if(led < LED_COUNT)
	{
		hal_gpio_clear_pin(led_pins[led].port, led_pins[led].pin);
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
