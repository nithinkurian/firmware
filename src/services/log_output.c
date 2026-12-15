/*
 * The log output (log_output.h): picks the LOG_OUT driver (SConstruct defines LOG_OUT_UART,
 * LOG_OUT_SEMI, LOG_OUT_SWO or LOG_OUT_CDC) and sends every log line and printf through it.
 *
 * Docs: src/services/drivers.md; docs/guides/console.md (reading each output on the PC).
 */
#include "log_output.h"
#include "driver.h"
#include <stddef.h>

//log_output_on_receive(): set by the app once its tasks exist, called from the receive interrupt
static void (*volatile receive_callback)(void *arg);
static void *volatile receive_arg;

static void console_received(void *unused)
{
	(void)unused;
	void (*callback)(void *arg) = receive_callback;
	if(callback != NULL)
	{
		callback(receive_arg);
	}
}

#if defined(LOG_OUT_SEMI)
#include "drv/hal_semihosting.h"
#define LOG_DRIVER	(&hal_semihosting)
#define LOG_NAME	"semi (debugger)"
#define LOG_GET_BAUD	0U		//no baud rate: the debugger polls
#define LOG_CAN_READ	false
#elif defined(LOG_OUT_SWO)
#include "drv/hal_swo.h"
#define LOG_DRIVER	(&hal_swo)
#define LOG_NAME	"SWO (PB3)"
#define LOG_GET_BAUD	HAL_SWO_IOCTL_GET_BAUD
#define LOG_CAN_READ	false	//SWO only goes out
#elif defined(LOG_OUT_CDC)
#include "drv/hal_usb_cdc.h"
#define LOG_DRIVER	hal_usb_cdc_console
#define LOG_NAME	"CDC (user USB)"
#define LOG_GET_BAUD	0U		//USB packet framing, no UART baud
#define LOG_CAN_READ	true
static const hal_usb_cdc_config_t console_config = { .on_receive = console_received };
#define LOG_CONFIG	(&console_config)
#else
#include "drv/hal_usart.h"
#define LOG_DRIVER	hal_usart_console	//already a pointer: the board picks the instance
#define LOG_NAME	"UART (ST-LINK VCP)"
#define LOG_GET_BAUD	HAL_USART_IOCTL_GET_BAUD
#define LOG_CAN_READ	true
#ifndef CONSOLE_BAUD
#define CONSOLE_BAUD	HAL_USART_DEFAULT_BAUD	//SConstruct sets it from BAUD=
#endif
#ifndef CONSOLE_DMA
#define CONSOLE_DMA	1	//SConstruct sets it from UART_DMA=; 0: the TX and RX FIFO interrupts
#endif
//The rest of the config stays 0: the board's default pins and buffers, priority, no timeouts
static const hal_usart_config_t console_config = { .baud_rate = CONSOLE_BAUD, .on_receive = console_received,
	.tx_dma = (CONSOLE_DMA != 0), .rx_dma = (CONSOLE_DMA != 0) };
#define LOG_CONFIG	(&console_config)
#endif

#ifndef LOG_CONFIG
#define LOG_CONFIG	NULL	//semihosting and SWO: their defaults
#endif

bool log_output_init(void)
{
	return (driver_init(LOG_DRIVER, LOG_CONFIG) == DRIVER_OK) && (driver_start(LOG_DRIVER) == DRIVER_OK);
}

void log_output_write(const void *buffer, uint32_t length)
{
	(void)driver_write(LOG_DRIVER, buffer, length, NULL);	//nowhere to report a failure to
}

bool log_output_can_read(void)
{
	return LOG_CAN_READ;
}

//arg first: the interrupt may run between the two stores and must never see the new callback
//with the old arg
void log_output_on_receive(void (*callback)(void *arg), void *arg)
{
	receive_callback = NULL;
	receive_arg = arg;
	receive_callback = callback;
}

uint32_t log_output_read(void *buffer, uint32_t length)
{
	uint32_t got = 0;
	if(LOG_CAN_READ)
	{
		(void)driver_read(LOG_DRIVER, buffer, length, &got);	//done is right on an error too
	}
	return got;
}

void log_output_flush(void)
{
	(void)driver_ioctl(LOG_DRIVER, DRIVER_IOCTL_FLUSH, NULL);
}

const char *log_output_name(void)
{
	return LOG_NAME;
}

bool log_output_errors(log_output_errors_t *errors)
{
#if defined(LOG_OUT_UART) || (!defined(LOG_OUT_SEMI) && !defined(LOG_OUT_SWO) && !defined(LOG_OUT_CDC))
	hal_usart_errors_t counters;
	if(driver_ioctl(LOG_DRIVER, HAL_USART_IOCTL_GET_ERRORS, &counters) != DRIVER_OK)
	{
		return false;
	}
	errors->overrun = counters.overrun;
	errors->framing = counters.framing;
	errors->noise = counters.noise;
	errors->parity = counters.parity;
	errors->dropped = counters.rx_dropped;
	return true;
#else
	(void)errors;
	return false;
#endif
}

bool log_output_clear_errors(void)
{
#if defined(LOG_OUT_UART) || (!defined(LOG_OUT_SEMI) && !defined(LOG_OUT_SWO) && !defined(LOG_OUT_CDC))
	return driver_ioctl(LOG_DRIVER, HAL_USART_IOCTL_CLEAR_ERRORS, NULL) == DRIVER_OK;
#else
	return false;
#endif
}

uint32_t log_output_baud(void)
{
	uint32_t baud = 0;
	if((LOG_GET_BAUD == 0U) || (driver_ioctl(LOG_DRIVER, LOG_GET_BAUD, &baud) != DRIVER_OK))
	{
		return 0;
	}
	return baud;
}

const char *log_output_dma(void)
{
#if defined(LOG_OUT_UART) || (!defined(LOG_OUT_SEMI) && !defined(LOG_OUT_SWO) && !defined(LOG_OUT_CDC))
	uint32_t dma = 0;
	if(driver_ioctl(LOG_DRIVER, HAL_USART_IOCTL_DMA, &dma) != DRIVER_OK)
	{
		return "";
	}
	switch(dma & (HAL_USART_DMA_TX | HAL_USART_DMA_RX))
	{
		case HAL_USART_DMA_TX | HAL_USART_DMA_RX:
			return "tx and rx";
		case HAL_USART_DMA_TX:
			return "tx";
		case HAL_USART_DMA_RX:
			return "rx";
		default:
			return "";
	}
#else
	return "";
#endif
}
