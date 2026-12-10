#include "log.h"
#include "led.h"
#include "rtos.h"
#include "print_colour.h"
#include <inttypes.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#ifndef LOG_LEVEL
#define LOG_LEVEL	LOG_LEVEL_INF
#endif

#ifndef LOG_COLOUR
#define LOG_COLOUR	1
#endif

#define LOG_LINE_MAX	160

#if LOG_COLOUR
static const char * const level_colour[] = {"", BOLD_RED, YELLOW_COLOUR, "", DARK_GRAY_COLOUR};
#define LINE_END	RESET_COLOUR "\r\n"
#else
static const char * const level_colour[] = {"", "", "", "", ""};
#define LINE_END	"\r\n"
#endif

static const char level_letter[] = {'?', 'E', 'W', 'I', 'D'};

//The whole line is formatted on the stack and sent with a single write(), which goes straight to
//_write (UART or semihosting) without stdio buffering. Another task can still preempt inside
//_write, but lines no longer get split at every printf conversion.
void log_write(int level, const char *tag, const char *format, ...)
{
	if(level < LOG_LEVEL_ERR || level > LOG_LEVEL)
	{
		return;
	}

	char line[LOG_LINE_MAX];
	const size_t end_length = sizeof(LINE_END) - 1;
	const size_t room = sizeof(line) - end_length;	//always leave space for LINE_END

	//The tick is 1 ms on every backend; shown as time since start, HH:MM:SS.mmm (hours keep counting past 99)
	uint32_t ms = get_rtos_tick_count();
	uint32_t seconds = ms / 1000U;
	int length = snprintf(line, room, "%s%02"PRIu32":%02"PRIu32":%02"PRIu32".%03"PRIu32" %c %-6s : ",
			level_colour[level], seconds / 3600U, (seconds / 60U) % 60U, seconds % 60U, ms % 1000U,
			level_letter[level], tag);
	if(length < 0)
	{
		return;
	}
	if((size_t)length >= room)
	{
		length = room - 1;
	}

	va_list args;
	va_start(args, format);
	int message_length = vsnprintf(line + length, room - length, format, args);
	va_end(args);
	if(message_length > 0)
	{
		//vsnprintf returns the untruncated length; clamp to what fitted
		size_t space = room - length - 1;
		length += ((size_t)message_length > space) ? (int)space : message_length;
	}

	memcpy(line + length, LINE_END, end_length);
	length += end_length;
	//Nowhere to report a failed write to
	ssize_t written = write(STDOUT_FILENO, line, length);
	(void)written;

	if(level == LOG_LEVEL_ERR)
	{
		turn_on_led(RED);
	}
}
