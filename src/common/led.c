#include "led.h"
#include "hal_gpio.h"
#include "hal_cpu.h"

#define LAMP_TEST_MS	300

void led_init()
{
	hal_gpio_init();
}

void turn_on_led(led_t led)
{
	switch(led)
	{
	case YELLOW:
		hal_gpio_set_pin(PORT_B,0);
		break;
	case BLUE:
		hal_gpio_set_pin(PORT_B,7);
		break;
	case RED:
		hal_gpio_set_pin(PORT_B,14);
		break;

	}
}



void turn_off_led(led_t led)
{
	switch(led)
	{
	case YELLOW:
		hal_gpio_clear_pin(PORT_B,0);
		break;
	case BLUE:
		hal_gpio_clear_pin(PORT_B,7);
		break;
	case RED:
		hal_gpio_clear_pin(PORT_B,14);
		break;
	}
}

void turn_off_all_leds(void)
{
	turn_off_led(YELLOW);
	turn_off_led(BLUE);
	turn_off_led(RED);
}

//Busy wait, so it works before the scheduler starts. A visible flash at power-up or reset
//also shows when the board resets unexpectedly.
void led_lamp_test(void)
{
	turn_on_led(YELLOW);
	turn_on_led(BLUE);
	turn_on_led(RED);
	busy_delay_ms(LAMP_TEST_MS);
	turn_off_all_leds();
}

void toggle_led(led_t led,bool * current_state)
{
	if(*current_state)
	{
		turn_off_led(led);
		*current_state = false;
	}
	else
	{
		turn_on_led(led);
		*current_state = true;
	}
}

		