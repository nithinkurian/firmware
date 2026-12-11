/*
 * The log output (log_output.h): picks the LOG_OUT driver (SConstruct defines LOG_OUT_UART, LOG_OUT_SEMI or
 * LOG_OUT_SWO) and sends every log line and printf through it.
 *
 * Docs: docs/design/drivers.md; docs/guides/logs.md (reading each output on the PC).
 */
#include "log_output.h"
#include "driver.h"

#if defined(LOG_OUT_SEMI)
#include "drv/hal_semihosting.h"
#define LOG_DRIVER	(&hal_semihosting)
#define LOG_NAME	"semi"
#define LOG_GET_BAUD	0U		//no baud rate: the debugger polls
#define LOG_CAN_READ	false
#elif defined(LOG_OUT_SWO)
#include "drv/hal_swo.h"
#define LOG_DRIVER	(&hal_swo)
#define LOG_NAME	"swo"
#define LOG_GET_BAUD	HAL_SWO_IOCTL_GET_BAUD
#define LOG_CAN_READ	false	//SWO only goes out
#else
#include "drv/hal_usart.h"
#define LOG_DRIVER	hal_usart_console	//already a pointer: the board picks the instance
#define LOG_NAME	"uart"
#define LOG_GET_BAUD	HAL_USART_IOCTL_GET_BAUD
#define LOG_CAN_READ	true
#ifndef CONSOLE_BAUD
#define CONSOLE_BAUD	HAL_USART_DEFAULT_BAUD	//SConstruct sets it from BAUD=
#endif
//The rest of the config stays 0: the board's default pins and buffer, priority, no write timeout
static const hal_usart_config_t console_config = { .baud_rate = CONSOLE_BAUD };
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

uint32_t log_output_baud(void)
{
	uint32_t baud = 0;
	if((LOG_GET_BAUD == 0U) || (driver_ioctl(LOG_DRIVER, LOG_GET_BAUD, &baud) != DRIVER_OK))
	{
		return 0;
	}
	return baud;
}
