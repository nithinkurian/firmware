#ifndef DRIVER_H
#define DRIVER_H

/*
 * One lifecycle for every driver: the console UART, semihosting and SWO output (one of them
 * chosen by LOG_OUT, see log_output.h) and the GPIO pins. Each driver fills in a driver_ops_t; callers only use the
 * driver_*() functions below, which check the state before calling the driver, so a driver
 * never sees a call it isn't ready for.
 *
 *   UNINIT --init(config)--> READY --start--> RUNNING
 *      ^                     |  ^               |
 *      |                     |  +-----stop------+
 *      +--------deinit-------+-------deinit-----+   (from RUNNING it stops first)
 *
 *   READY:   ioctl allowed (settings that need the hardware stopped)
 *   RUNNING: read, write and ioctl allowed
 *   ERROR:   a failed init, start or stop ends here; only deinit is allowed, then init again
 *
 * init, start, stop and deinit are for startup and shutdown code in one thread. driver_read,
 * driver_write and driver_ioctl only read the state, so they can be called from any task or
 * handler, as far as the driver itself allows (the console UART does).
 * Implemented in src/services/driver.c.
 *
 * Docs: src/services/drivers.md.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum
{
	DRIVER_OK = 0,
	DRIVER_ERR_PARAM,		//NULL pointer, bad config value, unknown ioctl request
	DRIVER_ERR_STATE,		//not allowed in the driver's current state (e.g. write before start)
	DRIVER_ERR_UNSUPPORTED,	//the driver has no such operation (its ops entry is NULL)
	DRIVER_ERR_BUSY,		//the driver can't take the request now; try again later
	DRIVER_ERR_TIMEOUT,		//the hardware didn't finish in time
	DRIVER_ERR_HW,			//the hardware reported an error
} driver_status_t;

typedef enum
{
	DRIVER_UNINIT = 0,	//not set up; a zero-initialized driver_t starts here
	DRIVER_READY,		//configured, not running: ioctl and start allowed
	DRIVER_RUNNING,		//read, write and ioctl allowed
	DRIVER_ERROR,		//a lifecycle step failed; deinit, then init again
} driver_state_t;

//ioctl requests every driver may answer; a driver numbers its own from DRIVER_IOCTL_DRIVER_BASE
enum
{
	DRIVER_IOCTL_FLUSH = 1,				//arg unused: send everything still buffered before returning,
										//without interrupts (cpu_halt, fault handlers)
	DRIVER_IOCTL_DRIVER_BASE = 0x100,
};

typedef struct driver driver_t;

//What a driver implements. Any entry may be NULL: the call then returns DRIVER_ERR_UNSUPPORTED,
//except stop and deinit, which then just change the state (nothing to undo).
//read and write report how many bytes they moved in *done, which is never NULL.
typedef struct
{
	driver_status_t (*init)(driver_t *drv, const void *config);
	driver_status_t (*start)(driver_t *drv);
	driver_status_t (*read)(driver_t *drv, void *buffer, uint32_t length, uint32_t *done);
	driver_status_t (*write)(driver_t *drv, const void *buffer, uint32_t length, uint32_t *done);
	//DRIVER_IOCTL_* above, or the driver's own (HAL_USART_IOCTL_* in hal_usart.h, ...)
	driver_status_t (*ioctl)(driver_t *drv, uint32_t request, void *arg);
	driver_status_t (*stop)(driver_t *drv);
	driver_status_t (*deinit)(driver_t *drv);
} driver_ops_t;

//One driver instance. Defined by the board code with DRIVER_DEFINE; the state is only changed
//by the driver_*() functions.
struct driver
{
	const char *name;			//for log messages
	const driver_ops_t *ops;
	void *ctx;					//the instance's own data, for drivers with several instances; may be NULL
	volatile driver_state_t state;
};

#define DRIVER_DEFINE(var, drv_name, drv_ops)	DRIVER_DEFINE_CTX(var, drv_name, drv_ops, NULL)
//An instance of a driver that serves several (USART1, USART2...): the ops find their data in drv->ctx
#define DRIVER_DEFINE_CTX(var, drv_name, drv_ops, drv_ctx) \
	driver_t var = { .name = (drv_name), .ops = (drv_ops), .ctx = (drv_ctx), .state = DRIVER_UNINIT }

//config is the driver's own struct (hal_usart_config_t, ...); NULL means its defaults.
//UNINIT -> READY, or ERROR if the driver fails.
driver_status_t driver_init(driver_t *drv, const void *config);
//READY -> RUNNING, or ERROR if the driver fails
driver_status_t driver_start(driver_t *drv);
//RUNNING only. done (may be NULL) gets the number of bytes moved, also on an error.
driver_status_t driver_read(driver_t *drv, void *buffer, uint32_t length, uint32_t *done);
driver_status_t driver_write(driver_t *drv, const void *buffer, uint32_t length, uint32_t *done);
//READY or RUNNING; the driver may refuse a request in one of them with DRIVER_ERR_STATE
driver_status_t driver_ioctl(driver_t *drv, uint32_t request, void *arg);
//RUNNING -> READY, or ERROR if the driver fails
driver_status_t driver_stop(driver_t *drv);
//READY, RUNNING (stopped first) or ERROR -> UNINIT. Always ends in UNINIT, so init can be retried.
driver_status_t driver_deinit(driver_t *drv);

//True between a successful start and stop
bool driver_is_running(const driver_t *drv);
//"UNINIT", "READY", ... and "OK", "ERR_PARAM", ... for log messages
const char *driver_state_name(driver_state_t state);
const char *driver_status_name(driver_status_t status);

#endif // DRIVER_H
