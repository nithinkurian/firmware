/*
 * hal_gpio.h on the PC: no pins. Output changes become debug log lines with the pin's name from
 * the config table; inputs read low and interrupt pins never fire. init checks the config as
 * the board does, so a table that would fail there fails here too.
 *
 * Docs: src/bsp/include/drv/hal_gpio.h; src/services/drivers.md; docs/guides/console.md "LEDs".
 */
#include "drv/hal_gpio.h"
#include "log.h"

static const hal_gpio_config_t *pins_config;	//set by init, cleared by deinit

//Logged at debug level (shown with the default LOG=dbg), not info, so a LOG=inf build isn't
//flooded by the yellow heartbeat
static void log_output_pin(uint8_t index, const char *level)
{
	if(driver_is_running(&hal_gpio) && (pins_config != NULL) && (index < pins_config->count) &&
		(pins_config->pins[index].mode == HAL_GPIO_OUTPUT))
	{
		LOG_DBG("gpio", "%s %s", pins_config->pins[index].name, level);
	}
}

void hal_gpio_set(uint8_t index)
{
	log_output_pin(index, "on");
}

void hal_gpio_clear(uint8_t index)
{
	log_output_pin(index, "off");
}

//No inputs on the PC: every pin reads low (button not pressed)
bool hal_gpio_read(uint8_t index)
{
	(void)index;
	return false;
}

static driver_status_t gpio_init_op(driver_t *drv, const void *config)
{
	(void)drv;
	if(!hal_gpio_config_valid(config))
	{
		return DRIVER_ERR_PARAM;
	}
	pins_config = config;
	return DRIVER_OK;
}

static driver_status_t gpio_deinit_op(driver_t *drv)
{
	(void)drv;
	pins_config = NULL;
	return DRIVER_OK;
}

static const driver_ops_t gpio_ops =
{
	.init   = gpio_init_op,
	.deinit = gpio_deinit_op,
};

DRIVER_DEFINE(hal_gpio, "gpio", &gpio_ops);
