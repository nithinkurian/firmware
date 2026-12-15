#ifndef USB_BOARD_H
#define USB_BOARD_H

/*
 * Nucleo CN13 OTG FS + TinyUSB bring-up. Call usb_board_init() once after clocks;
 * call usb_board_task() often (dedicated usb task). Task-context tud_* callers must
 * hold usb_board_lock() (not recursive — do not call usb_board_task while locked).
 */

void usb_board_init(void);
void usb_board_task(void);
void usb_board_lock(void);
void usb_board_unlock(void);

#endif /* USB_BOARD_H */
