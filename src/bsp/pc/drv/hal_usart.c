/*
 * drv/hal_usart.h on the PC: every instance writes to stdout, the console (the same instance as on
 * the board, hal_usart3) also reads stdin. ./build.sh uart can read the output too (--port -),
 * which is how test/smoke_pc.sh checks the PC build; typing into ./build.sh run pc reaches read.
 *
 *   stdin --reader thread (stands in for the USART interrupt)--> rx ring --> usart_read_op()
 *                                  `--> on_receive(on_receive_arg)
 *
 * The reader thread starts with the console's driver_start, blocks in read() and ends at the end
 * of stdin; with no stdin (/dev/null) it ends at once and read returns nothing. The other
 * instances receive nothing. No pins or line, so of the config only baud_rate, read_timeout_ms
 * and on_receive are used, and of the error counters only rx_dropped. write() to stdout doesn't
 * wait for room, so write_timeout_ms has nothing to limit.
 *
 * Docs: src/bsp/include/drv/hal_usart.h; src/services/drivers.md; docs/guides/console.md "UART tool".
 */
#include "drv/hal_usart.h"
#include <errno.h>
#include <pthread.h>
#include <stddef.h>
#include <time.h>
#include <unistd.h>

#define RX_RING_SIZE	256U	//power of two, like the board console's

//One per instance, in drv->ctx
typedef struct
{
    uint32_t baud_rate;
    uint32_t read_timeout_ms;
    void (*on_receive)(void *arg);
    void *on_receive_arg;
    hal_usart_errors_t errors;
    uint8_t rx_ring[RX_RING_SIZE];
    uint32_t rx_head;			//written by the reader thread
    uint32_t rx_tail;			//written by usart_read_op
    pthread_mutex_t lock;		//rx_head, rx_tail, errors
    pthread_cond_t received;	//for read with read_timeout_ms
    bool reader_started;
} usart_t;

static uint32_t rx_used(const usart_t *u)
{
    return (u->rx_head - u->rx_tail) & (RX_RING_SIZE - 1U);
}

static driver_status_t usart_init_op(driver_t *drv, const void *config)
{
    usart_t *u = drv->ctx;
    const hal_usart_config_t *usart_config = config;
    u->baud_rate = ((usart_config != NULL) && (usart_config->baud_rate != 0U)) ? usart_config->baud_rate : HAL_USART_DEFAULT_BAUD;
    u->read_timeout_ms = (usart_config != NULL) ? usart_config->read_timeout_ms : 0U;
    u->on_receive = (usart_config != NULL) ? usart_config->on_receive : NULL;
    u->on_receive_arg = (usart_config != NULL) ? usart_config->on_receive_arg : NULL;
    u->errors = (hal_usart_errors_t){0};
    u->rx_head = 0;
    u->rx_tail = 0;
    return DRIVER_OK;
}

//The interrupt's job on the board: stores what stdin gives (dropping what doesn't fit, like a
//full ring there), wakes a waiting read, then calls on_receive outside the lock
static void *stdin_reader(void *arg)
{
    usart_t *u = arg;
    uint8_t chunk[64];
    ssize_t got;
    while(((got = read(STDIN_FILENO, chunk, sizeof(chunk))) > 0) || ((got < 0) && (errno == EINTR)))
    {
        pthread_mutex_lock(&u->lock);
        for(ssize_t i = 0; i < got; i++)
        {
            uint32_t next = (u->rx_head + 1U) & (RX_RING_SIZE - 1U);
            if(next != u->rx_tail)
            {
                u->rx_ring[u->rx_head] = chunk[i];
                u->rx_head = next;
            }
            else
            {
                u->errors.rx_dropped++;
            }
        }
        pthread_cond_broadcast(&u->received);
        pthread_mutex_unlock(&u->lock);
        if((got > 0) && (u->on_receive != NULL))
        {
            u->on_receive(u->on_receive_arg);
        }
    }
    return NULL;	//end of stdin
}

//Only the console reads stdin, once: a second reader would split the bytes between the two
static driver_status_t usart_start_op(driver_t *drv)
{
    usart_t *u = drv->ctx;
    if((drv != hal_usart_console) || u->reader_started)
    {
        return DRIVER_OK;
    }
    pthread_t thread;
    if(pthread_create(&thread, NULL, stdin_reader, u) != 0)
    {
        return DRIVER_ERR_HW;
    }
    pthread_detach(thread);
    u->reader_started = true;
    return DRIVER_OK;
}

//With read_timeout_ms, waits for the first byte on the condition variable the reader signals
static driver_status_t usart_read_op(driver_t *drv, void *buffer, uint32_t length, uint32_t *done)
{
    usart_t *u = drv->ctx;
    uint8_t *bytes = buffer;
    uint32_t got = 0;
    driver_status_t status = DRIVER_OK;
    pthread_mutex_lock(&u->lock);
    if((length > 0U) && (rx_used(u) == 0U) && (u->read_timeout_ms != 0U))
    {
        struct timespec deadline;
        clock_gettime(CLOCK_REALTIME, &deadline);
        deadline.tv_sec += u->read_timeout_ms / 1000U;
        deadline.tv_nsec += (long)(u->read_timeout_ms % 1000U) * 1000000L;
        if(deadline.tv_nsec >= 1000000000L)
        {
            deadline.tv_sec++;
            deadline.tv_nsec -= 1000000000L;
        }
        while((rx_used(u) == 0U) && (status == DRIVER_OK))
        {
            if(pthread_cond_timedwait(&u->received, &u->lock, &deadline) == ETIMEDOUT)
            {
                status = DRIVER_ERR_TIMEOUT;
            }
        }
        if(rx_used(u) != 0U)
        {
            status = DRIVER_OK;
        }
    }
    while((got < length) && (u->rx_tail != u->rx_head))
    {
        bytes[got++] = u->rx_ring[u->rx_tail];
        u->rx_tail = (u->rx_tail + 1U) & (RX_RING_SIZE - 1U);
    }
    pthread_mutex_unlock(&u->lock);
    *done = got;
    return status;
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
            pthread_mutex_lock(&u->lock);
            *(hal_usart_errors_t *)arg = u->errors;
            pthread_mutex_unlock(&u->lock);
            return DRIVER_OK;
        case HAL_USART_IOCTL_CLEAR_ERRORS:
            pthread_mutex_lock(&u->lock);
            u->errors = (hal_usart_errors_t){0};
            pthread_mutex_unlock(&u->lock);
            return DRIVER_OK;
        case HAL_USART_IOCTL_RX_AVAILABLE:
            if(arg == NULL)
            {
                return DRIVER_ERR_PARAM;
            }
            pthread_mutex_lock(&u->lock);
            *(uint32_t *)arg = rx_used(u);
            pthread_mutex_unlock(&u->lock);
            return DRIVER_OK;
        case HAL_USART_IOCTL_DMA:
            if(arg == NULL)
            {
                return DRIVER_ERR_PARAM;
            }
            *(uint32_t *)arg = 0;	//stdin and stdout: no DMA
            return DRIVER_OK;
        default:
            return DRIVER_ERR_PARAM;
    }
}

static const driver_ops_t usart_ops =
{
    .init  = usart_init_op,
    .start = usart_start_op,
    .read  = usart_read_op,
    .write = usart_write_op,
    .ioctl = usart_ioctl_op,
};

#define USART_INSTANCE(var, drv_name) \
    static usart_t var##_ctx = { .lock = PTHREAD_MUTEX_INITIALIZER, .received = PTHREAD_COND_INITIALIZER }; \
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
