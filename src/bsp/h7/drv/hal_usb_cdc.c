/*
 * LOG_OUT=cdc console on Nucleo user USB (CN13) via TinyUSB CDC ACM.
 * All tud_cdc_* / tud_task calls run under usb_board_lock (TinyUSB is not thread-safe).
 */
#include "drv/hal_usb_cdc.h"
#include "usb_board.h"
#include "tusb.h"
#include <stddef.h>
#include <string.h>
#include <stdbool.h>

#define WRITE_SPIN_LIMIT	1000000U

static void (*rx_cb)(void *arg);
static void *rx_arg;
static bool started;
static volatile bool host_open_event;

static driver_status_t cdc_init_op(driver_t *drv, const void *config)
{
	(void)drv;
	const hal_usb_cdc_config_t *cfg = config;
	rx_cb = (cfg != NULL) ? cfg->on_receive : NULL;
	rx_arg = (cfg != NULL) ? cfg->on_receive_arg : NULL;
	usb_board_init();
	started = false;
	return DRIVER_OK;
}

static driver_status_t cdc_start_op(driver_t *drv)
{
	(void)drv;
	started = true;
	return DRIVER_OK;
}

static driver_status_t cdc_write_op(driver_t *drv, const void *buffer, uint32_t length, uint32_t *done)
{
	(void)drv;
	const uint8_t *p = buffer;
	uint32_t left = length;
	uint32_t spun = 0;

	*done = 0;
	if(!started) {
		return DRIVER_ERR_STATE;
	}
	usb_board_lock();
	while(left > 0U) {
		tud_task();
		if(!tud_cdc_connected()) {
			if(++spun > WRITE_SPIN_LIMIT) {
				usb_board_unlock();
				return (*done > 0U) ? DRIVER_OK : DRIVER_ERR_TIMEOUT;
			}
			continue;
		}
		uint32_t avail = tud_cdc_write_available();
		if(avail == 0U) {
			tud_cdc_write_flush();
			tud_task();
			if(++spun > WRITE_SPIN_LIMIT) {
				usb_board_unlock();
				return (*done > 0U) ? DRIVER_OK : DRIVER_ERR_TIMEOUT;
			}
			continue;
		}
		uint32_t n = (left < avail) ? left : avail;
		uint32_t wr = tud_cdc_write(p, n);
		tud_cdc_write_flush();
		p += wr;
		left -= wr;
		*done += wr;
		spun = 0;
	}
	usb_board_unlock();
	return DRIVER_OK;
}

static driver_status_t cdc_read_op(driver_t *drv, void *buffer, uint32_t length, uint32_t *done)
{
	(void)drv;
	*done = 0;
	if(!started || length == 0U) {
		return DRIVER_OK;
	}
	usb_board_lock();
	tud_task();
	uint32_t avail = tud_cdc_available();
	if(avail == 0U) {
		usb_board_unlock();
		return DRIVER_OK;
	}
	uint32_t n = (avail < length) ? avail : length;
	*done = tud_cdc_read(buffer, n);
	usb_board_unlock();
	return DRIVER_OK;
}

static driver_status_t cdc_ioctl_op(driver_t *drv, uint32_t request, void *arg)
{
	(void)drv;
	(void)arg;
	if(request == DRIVER_IOCTL_FLUSH) {
		usb_board_lock();
		if(tud_cdc_connected()) {
			tud_cdc_write_flush();
		}
		tud_task();
		usb_board_unlock();
		return DRIVER_OK;
	}
	return DRIVER_ERR_PARAM;
}

static driver_status_t cdc_stop_op(driver_t *drv)
{
	(void)drv;
	started = false;
	return DRIVER_OK;
}

static const driver_ops_t cdc_ops = {
	.init = cdc_init_op,
	.start = cdc_start_op,
	.read = cdc_read_op,
	.write = cdc_write_op,
	.ioctl = cdc_ioctl_op,
	.stop = cdc_stop_op,
};

DRIVER_DEFINE(hal_usb_cdc, "usb-cdc", &cdc_ops);
driver_t *const hal_usb_cdc_console = &hal_usb_cdc;

bool hal_usb_cdc_take_host_open(void)
{
	if(!host_open_event) {
		return false;
	}
	host_open_event = false;
	return true;
}

/* TinyUSB: host opened the CDC data interface — runs under tud_task (lock already held). */
void tud_cdc_rx_cb(uint8_t itf)
{
	(void)itf;
	if(rx_cb != NULL) {
		rx_cb(rx_arg);
	}
}

/* DTR set when a terminal opens the ACM device; do not LOG here (would nest under the USB lock). */
void tud_cdc_line_state_cb(uint8_t itf, bool dtr, bool rts)
{
	(void)itf;
	(void)rts;
	if(dtr) {
		host_open_event = true;
	}
}
