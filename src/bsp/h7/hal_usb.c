/*
 * H7: CN13 OTG FS + TinyUSB (usb_board). Always init so the device enumerates
 * even when the console stays on USART3 (LOG_OUT=uart).
 */
#include "hal_usb.h"
#include "usb_board.h"

void hal_usb_init(void)
{
	usb_board_init();
}

void hal_usb_task(void)
{
	usb_board_task();
}
