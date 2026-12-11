/*
 * hal_usart.h on the PC: the console is stdout. ./build.sh uart can read it too (--port -), which
 * is how test/smoke_pc.sh checks the PC build.
 *
 * Docs: src/bsp/include/hal_usart.h; docs/design/drivers.md; docs/guides/logs.md "UART tool".
 */
#include "hal_usart.h"
#include <stddef.h>
#include <unistd.h>

static uint32_t baud_rate;

//stdout needs no setup; the baud rate is only kept for HAL_USART_IOCTL_GET_BAUD
static driver_status_t usart_init_op(driver_t *drv, const void *config)
{
    (void)drv;
    const hal_usart_config_t *usart_config = config;
    baud_rate = (usart_config != NULL) ? usart_config->baud_rate : HAL_USART_DEFAULT_BAUD;
    return (baud_rate != 0U) ? DRIVER_OK : DRIVER_ERR_PARAM;
}

//Same path as log_write (unbuffered write to stdout), so raw serial output and log lines stay in order
static driver_status_t usart_write_op(driver_t *drv, const void *buffer, uint32_t length, uint32_t *done)
{
    (void)drv;
    ssize_t written = write(STDOUT_FILENO, buffer, length);
    *done = (written > 0) ? (uint32_t)written : 0U;
    return (*done == length) ? DRIVER_OK : DRIVER_ERR_HW;
}

//write() has already handed everything to the OS, so FLUSH has nothing to do
static driver_status_t usart_ioctl_op(driver_t *drv, uint32_t request, void *arg)
{
    (void)drv;
    switch(request)
    {
        case HAL_USART_IOCTL_FLUSH:
            return DRIVER_OK;
        case HAL_USART_IOCTL_GET_BAUD:
            if(arg == NULL)
            {
                return DRIVER_ERR_PARAM;
            }
            *(uint32_t *)arg = baud_rate;
            return DRIVER_OK;
        default:
            return DRIVER_ERR_PARAM;
    }
}

static const driver_ops_t usart_ops =
{
    .init  = usart_init_op,
    .write = usart_write_op,
    .ioctl = usart_ioctl_op,
};

DRIVER_DEFINE(hal_usart_console, "stdout", &usart_ops);
