/*
 * drv/hal_usart.h on the PC: every instance writes to stdout and reads stdin, and the console is
 * the same instance as on the board (hal_usart3). ./build.sh uart can read it too (--port -),
 * which is how test/smoke_pc.sh checks the PC build; typing into ./build.sh run pc reaches read.
 *
 * No pins, ring, interrupt or line, so of the config only baud_rate and read_timeout_ms are kept,
 * and the error counters stay 0. write() to stdout doesn't wait for room, so write_timeout_ms has
 * nothing to limit. stdin is the OS's buffer, so RX_AVAILABLE says only whether something is there.
 *
 * Docs: src/bsp/include/drv/hal_usart.h; docs/design/drivers.md; docs/guides/logs.md "UART tool".
 */
#include "drv/hal_usart.h"
#include <poll.h>
#include <stddef.h>
#include <unistd.h>

//One per instance, in drv->ctx
typedef struct
{
    uint32_t baud_rate;
    uint32_t read_timeout_ms;
    hal_usart_errors_t errors;
} usart_t;

static driver_status_t usart_init_op(driver_t *drv, const void *config)
{
    usart_t *u = drv->ctx;
    const hal_usart_config_t *usart_config = config;
    u->baud_rate = ((usart_config != NULL) && (usart_config->baud_rate != 0U)) ? usart_config->baud_rate : HAL_USART_DEFAULT_BAUD;
    u->read_timeout_ms = (usart_config != NULL) ? usart_config->read_timeout_ms : 0U;
    u->errors = (hal_usart_errors_t){0};
    return DRIVER_OK;
}

//True when stdin has something (or is at its end, which read then reports as 0 bytes)
static bool stdin_ready(uint32_t timeout_ms)
{
    struct pollfd fd = { .fd = STDIN_FILENO, .events = POLLIN };
    return (poll(&fd, 1, (int)timeout_ms) > 0) && ((fd.revents & (POLLIN | POLLHUP)) != 0);
}

//What stdin has, up to length; a terminal hands over a line once Enter is pressed
static driver_status_t usart_read_op(driver_t *drv, void *buffer, uint32_t length, uint32_t *done)
{
    usart_t *u = drv->ctx;
    *done = 0;
    if(length == 0U)
    {
        return DRIVER_OK;
    }
    if(!stdin_ready(u->read_timeout_ms))
    {
        return (u->read_timeout_ms != 0U) ? DRIVER_ERR_TIMEOUT : DRIVER_OK;
    }
    ssize_t got = read(STDIN_FILENO, buffer, length);
    *done = (got > 0) ? (uint32_t)got : 0U;
    return (got >= 0) ? DRIVER_OK : DRIVER_ERR_HW;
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
    usart_t *u = drv->ctx;
    switch(request)
    {
        case DRIVER_IOCTL_FLUSH:
            return DRIVER_OK;
        case HAL_USART_IOCTL_GET_BAUD:
            if(arg == NULL)
            {
                return DRIVER_ERR_PARAM;
            }
            *(uint32_t *)arg = u->baud_rate;
            return DRIVER_OK;
        case HAL_USART_IOCTL_GET_ERRORS:
            if(arg == NULL)
            {
                return DRIVER_ERR_PARAM;
            }
            *(hal_usart_errors_t *)arg = u->errors;
            return DRIVER_OK;
        case HAL_USART_IOCTL_CLEAR_ERRORS:
            u->errors = (hal_usart_errors_t){0};
            return DRIVER_OK;
        case HAL_USART_IOCTL_RX_AVAILABLE:
            if(arg == NULL)
            {
                return DRIVER_ERR_PARAM;
            }
            *(uint32_t *)arg = stdin_ready(0) ? 1U : 0U;
            return DRIVER_OK;
        default:
            return DRIVER_ERR_PARAM;
    }
}

static const driver_ops_t usart_ops =
{
    .init  = usart_init_op,
    .read  = usart_read_op,
    .write = usart_write_op,
    .ioctl = usart_ioctl_op,
};

#define USART_INSTANCE(var, drv_name) \
    static usart_t var##_ctx; \
    DRIVER_DEFINE_CTX(var, drv_name, &usart_ops, &var##_ctx);

USART_INSTANCE(hal_usart1, "usart1")
USART_INSTANCE(hal_usart2, "usart2")
USART_INSTANCE(hal_usart3, "usart3")
USART_INSTANCE(hal_uart4,  "uart4")
USART_INSTANCE(hal_uart5,  "uart5")
USART_INSTANCE(hal_usart6, "usart6")
USART_INSTANCE(hal_uart7,  "uart7")
USART_INSTANCE(hal_uart8,  "uart8")

driver_t *const hal_usart_console = &hal_usart3;
