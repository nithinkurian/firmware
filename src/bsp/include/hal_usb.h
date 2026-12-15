#ifndef HAL_USB_H
#define HAL_USB_H

/*
 * Nucleo CN13 user USB (OTG FS + TinyUSB). Always brought up on the H7 so the
 * Pi sees CDC ACM even when LOG_OUT=uart; on the PC these are no-ops.
 *
 * Docs: src/bsp/h7/usb/; docs/roadmap.md (Done — user USB + CDC).
 */

void hal_usb_init(void);
void hal_usb_task(void);

#endif /* HAL_USB_H */
