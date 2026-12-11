/*
 * hal_gpio.h on the PC: no pins. LED changes become debug log lines; inputs read low.
 * The driver has no operations: driver.c only tracks its state, so the pin functions behave
 * as on the board before start and after stop.
 *
 * Docs: src/bsp/include/hal_gpio.h; docs/design/drivers.md; docs/guides/logs.md "LEDs".
 */
#include "hal_gpio.h"
#include "log.h"

//No LEDs on the PC: LED changes are logged at debug level (shown with the default LOG=dbg).
//Not at info level, so a LOG=inf build isn't flooded by the yellow heartbeat.
static const char * led_name(uint16_t pin_number)
{
	switch(pin_number)
	{
		case 0:  return "YELLOW";
		case 7:  return "BLUE";
		case 14: return "RED";
		default: return "?";
	}
}

//port_number is ignored: every LED is on port B, so the pin alone names it
void hal_gpio_set_pin(uint8_t port_number,uint16_t pin_number)
{
	if(driver_is_running(&hal_gpio))
	{
		LOG_DBG("led", "%s on", led_name(pin_number));
	}
}

void hal_gpio_clear_pin(uint8_t port_number,uint16_t pin_number)
{
	if(driver_is_running(&hal_gpio))
	{
		LOG_DBG("led", "%s off", led_name(pin_number));
	}
}

//No inputs on the PC: every pin reads low (button not pressed)
bool hal_gpio_pin_read(uint8_t port_number,uint16_t pin_number)
{
	return false;
}

static const driver_ops_t gpio_ops = { 0 };

DRIVER_DEFINE(hal_gpio, "gpio", &gpio_ops);
