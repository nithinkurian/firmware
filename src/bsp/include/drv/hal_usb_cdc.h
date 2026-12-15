#ifndef HAL_USB_CDC_H
#define HAL_USB_CDC_H

/*
 * USB CDC ACM console as a driver (driver.h). Used when LOG_OUT=cdc.
 * h7: TinyUSB on CN13 OTG FS; pc: stdout/stdin like the UART console.
 *
 *   init(config)  board USB + TinyUSB (h7); config may be NULL
 *   start         ready for write/read
 *   write         blocks until TinyUSB accepts the bytes (or timeout)
 *   read          non-blocking bytes from the CDC RX FIFO
 *   ioctl         DRIVER_IOCTL_FLUSH
 *
 * Docs: docs/roadmap.md (Done — CDC); src/bsp/h7/usb/; docs/guides/console.md
 */

#include "driver.h"
#include <stdint.h>

typedef struct
{
	void (*on_receive)(void *arg);	/* optional; called from USB/task context when RX has data */
	void *on_receive_arg;
} hal_usb_cdc_config_t;

extern driver_t *const hal_usb_cdc_console;

/* True once after the host opens CDC (DTR); clear by calling. Used to re-print the boot log-output line. */
bool hal_usb_cdc_take_host_open(void);

#endif /* HAL_USB_CDC_H */
