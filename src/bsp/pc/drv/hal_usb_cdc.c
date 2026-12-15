/*
 * LOG_OUT=cdc on the PC: same as UART console (stdout/stdin) so builds still exercise log_output.
 */
#include "drv/hal_usb_cdc.h"
#include <stddef.h>
#include <unistd.h>

static void (*rx_cb)(void *arg);
static void *rx_arg;

static driver_status_t cdc_init_op(driver_t *drv, const void *config)
{
	(void)drv;
	const hal_usb_cdc_config_t *cfg = config;
	rx_cb = (cfg != NULL) ? cfg->on_receive : NULL;
	rx_arg = (cfg != NULL) ? cfg->on_receive_arg : NULL;
	return DRIVER_OK;
}

static driver_status_t cdc_write_op(driver_t *drv, const void *buffer, uint32_t length, uint32_t *done)
{
	(void)drv;
	ssize_t written = write(STDOUT_FILENO, buffer, length);
	*done = (written > 0) ? (uint32_t)written : 0U;
	return (*done == length) ? DRIVER_OK : DRIVER_ERR_HW;
}

static driver_status_t cdc_read_op(driver_t *drv, void *buffer, uint32_t length, uint32_t *done)
{
	(void)drv;
	(void)rx_cb;
	(void)rx_arg;
	ssize_t n = read(STDIN_FILENO, buffer, length);
	*done = (n > 0) ? (uint32_t)n : 0U;
	return DRIVER_OK;
}

static driver_status_t cdc_ioctl_op(driver_t *drv, uint32_t request, void *arg)
{
	(void)drv;
	(void)arg;
	return (request == DRIVER_IOCTL_FLUSH) ? DRIVER_OK : DRIVER_ERR_PARAM;
}

static const driver_ops_t cdc_ops = {
	.init = cdc_init_op,
	.read = cdc_read_op,
	.write = cdc_write_op,
	.ioctl = cdc_ioctl_op,
};

DRIVER_DEFINE(hal_usb_cdc, "usb-cdc (stdio)", &cdc_ops);
driver_t *const hal_usb_cdc_console = &hal_usb_cdc;

bool hal_usb_cdc_take_host_open(void)
{
	return false;
}
