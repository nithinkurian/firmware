/*
 * Nucleo-H743ZI user USB (CN13): PA11/PA12 OTG FS + TinyUSB init/IRQ.
 * Docs: UM1974 §6.10; RM0433 USB OTG; roadmap Done — user USB + CDC.
 *
 * TinyUSB (OPT_OS_NONE) is not thread-safe: every tud_* from task context goes
 * through usb_board_lock/unlock. The OTG IRQ only calls tud_int_handler.
 */
#include "usb_board.h"
#include "hal_clock.h"
#include "gpio_pins.h"
#include "stm32h743xx.h"
#include "tusb.h"
#include "rtos.h"
#include <stdbool.h>

#define USB_DM_PIN	11U
#define USB_DP_PIN	12U
#define USB_AF_OTG_FS	10U	/* datasheet AF10 = OTG_FS */
#define RCC_AHB1ENR_USB2OTGFSEN		(1U << 27)
#define RCC_AHB1LPENR_USB2OTGFSULPILPEN	(1U << 27)

static mutex_handle_t usb_mutex;
static bool inited;

void OTG_FS_IRQHandler(void)
{
	tud_int_handler(0);
}

static void usb_pins_init(void)
{
	GPIO_Handle_t h;
	h.pGPIOx = GPIOA;
	h.gpio_pin_config.gpio_pin_mode = GPIO_MODE_ALTFN;
	h.gpio_pin_config.gpio_pin_speed = GPIO_OP_SPEED_HIGH;
	h.gpio_pin_config.gpio_pin_op_type = GPIO_OP_TYPE_PP;
	h.gpio_pin_config.gpio_pin_pupd_control = GPIO_PIN_NO_PUPD;
	h.gpio_pin_config.gpio_pin_alt_fun_mode = USB_AF_OTG_FS;
	h.gpio_pin_config.gpio_pin_number = USB_DM_PIN;
	gpio_pin_init(&h);
	h.gpio_pin_config.gpio_pin_number = USB_DP_PIN;
	gpio_pin_init(&h);
}

void usb_board_lock(void)
{
	/* Before the scheduler, main is alone; mutex take needs a task context. */
	if(!rtos_create_allowed() && (usb_mutex != NULL)) {
		(void)take_mutex(usb_mutex, RTOS_WAIT_FOREVER);
	}
}

void usb_board_unlock(void)
{
	if(!rtos_create_allowed() && (usb_mutex != NULL)) {
		(void)give_mutex(usb_mutex);
	}
}

void usb_board_init(void)
{
	if(inited) {
		return;
	}

	hal_clock_usb48_enable();
	usb_pins_init();

	/* USB2 OTG FS clock; clear ULPI LP clock so WFI does not kill FS PHY (ST H7 erratum / TinyUSB note) */
	RCC->AHB1ENR |= RCC_AHB1ENR_USB2OTGFSEN;
	(void)RCC->AHB1ENR;
	RCC->AHB1LPENR &= ~RCC_AHB1LPENR_USB2OTGFSULPILPEN;

	usb_mutex = create_mutex();
	nvic_set_priority(IRQ_NO_OTG_FS, NVIC_IRQ_PRIORITY5);
	(void)tusb_init();
	nvic_enable_irq(IRQ_NO_OTG_FS);
	inited = true;
}

void usb_board_task(void)
{
	usb_board_lock();
	tud_task();
	usb_board_unlock();
}
