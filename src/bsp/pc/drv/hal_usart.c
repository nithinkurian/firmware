/*
 * drv/hal_usart.h on the PC: every instance writes to stdout, and the console is the same
 * instance as on the board (hal_usart3). ./build.sh uart can read it too (--port -), which
 * is how test/smoke_pc.sh checks the PC build.
 *
 * Docs: src/bsp/include/drv/hal_usart.h; docs/design/drivers.md; docs/guides/logs.md "UART tool".
 */
#include "drv/hal_usart.h"
#include <stddef.h>
#include <unistd.h>

//stdout needs no setup or pins; the baud rate (drv->ctx, one per instance) is only kept for
//HAL_USART_IOCTL_GET_BAUD
static driver_status_t usart_init_op(driver_t *drv, const void *config)
{
    uint32_t *baud_rate = drv->ctx;
    const hal_usart_config_t *usart_config = config;
    *baud_rate = (usart_config != NULL) ? usart_config->baud_rate : HAL_USART_DEFAULT_BAUD;
    return (*baud_rate != 0U) ? DRIVER_OK : DRIVER_ERR_PARAM;
}

//Unbuffered write() to stdout, so each log line reaches the terminal in one piece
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
    const uint32_t *baud_rate = drv->ctx;
    switch(request)
    {
        case DRIVER_IOCTL_FLUSH:
            return DRIVER_OK;
        case HAL_USART_IOCTL_GET_BAUD:
            if(arg == NULL)
            {
                return DRIVER_ERR_PARAM;
            }
            *(uint32_t *)arg = *baud_rate;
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

#define USART_INSTANCE(var, drv_name) \
    static uint32_t var##_baud; \
    DRIVER_DEFINE_CTX(var, drv_name, &usart_ops, &var##_baud);

USART_INSTANCE(hal_usart1, "usart1")
USART_INSTANCE(hal_usart2, "usart2")
USART_INSTANCE(hal_usart3, "usart3")
USART_INSTANCE(hal_uart4,  "uart4")
USART_INSTANCE(hal_uart5,  "uart5")
USART_INSTANCE(hal_usart6, "usart6")
USART_INSTANCE(hal_uart7,  "uart7")
USART_INSTANCE(hal_uart8,  "uart8")

driver_t *const hal_usart_console = &hal_usart3;
