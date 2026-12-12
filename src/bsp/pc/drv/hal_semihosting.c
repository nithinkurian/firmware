/*
 * hal_semihosting.h on the PC: there is no debugger to talk to, so the output goes to stdout,
 * like the PC console UART. A LOG_OUT=semi build of pc still exercises log_output.c's choice.
 *
 * Docs: src/bsp/include/drv/hal_semihosting.h; src/services/drivers.md.
 */
#include "drv/hal_semihosting.h"
#include <unistd.h>

static driver_status_t semihosting_write_op(driver_t *drv, const void *buffer, uint32_t length, uint32_t *done)
{
	(void)drv;
	ssize_t written = write(STDOUT_FILENO, buffer, length);
	*done = (written > 0) ? (uint32_t)written : 0U;
	return (*done == length) ? DRIVER_OK : DRIVER_ERR_HW;
}

static driver_status_t semihosting_ioctl_op(driver_t *drv, uint32_t request, void *arg)
{
	(void)drv;
	(void)arg;
	return (request == DRIVER_IOCTL_FLUSH) ? DRIVER_OK : DRIVER_ERR_PARAM;
}

static const driver_ops_t semihosting_ops =
{
	.write = semihosting_write_op,
	.ioctl = semihosting_ioctl_op,
};

DRIVER_DEFINE(hal_semihosting, "semihosting (stdout)", &semihosting_ops);
