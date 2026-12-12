/*
 * hal_swo.h on the PC: no trace pin, so the output goes to stdout, like the PC console UART.
 * A LOG_OUT=swo build of pc still exercises log_output.c's choice.
 *
 * Docs: src/bsp/include/drv/hal_swo.h; src/services/drivers.md.
 */
#include "drv/hal_swo.h"
#include <stddef.h>
#include <unistd.h>

static uint32_t swo_baud;

static driver_status_t swo_init_op(driver_t *drv, const void *config)
{
	(void)drv;
	const hal_swo_config_t *swo_config = config;
	swo_baud = (swo_config != NULL) ? swo_config->baud_rate : HAL_SWO_DEFAULT_BAUD;
	return (swo_baud != 0U) ? DRIVER_OK : DRIVER_ERR_PARAM;
}

static driver_status_t swo_write_op(driver_t *drv, const void *buffer, uint32_t length, uint32_t *done)
{
	(void)drv;
	ssize_t written = write(STDOUT_FILENO, buffer, length);
	*done = (written > 0) ? (uint32_t)written : 0U;
	return (*done == length) ? DRIVER_OK : DRIVER_ERR_HW;
}

static driver_status_t swo_ioctl_op(driver_t *drv, uint32_t request, void *arg)
{
	(void)drv;
	switch(request)
	{
		case DRIVER_IOCTL_FLUSH:
			return DRIVER_OK;
		case HAL_SWO_IOCTL_GET_BAUD:
			if(arg == NULL)
			{
				return DRIVER_ERR_PARAM;
			}
			*(uint32_t *)arg = swo_baud;
			return DRIVER_OK;
		default:
			return DRIVER_ERR_PARAM;
	}
}

static const driver_ops_t swo_ops =
{
	.init  = swo_init_op,
	.write = swo_write_op,
	.ioctl = swo_ioctl_op,
};

DRIVER_DEFINE(hal_swo, "swo (stdout)", &swo_ops);
