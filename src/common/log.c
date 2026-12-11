/*
 * log_write(), behind the LOG_ERR/WRN/INF/DBG macros in log.h. One call = one line:
 *
 *   00:01:05.002 I rx     : got "Welcome to queue"
 *   └ time since start   │ └ tag, padded to 6
 *                        └ level letter: E W I D
 *
 * LOG= picks the most detailed level that is printed (LOG_LEVEL), COLOUR=0 drops the ANSI colours.
 * An error also turns the red LED on, so it is visible without a terminal.
 *
 * Docs: src/README.md "4. How a log line gets out"; readme.md "Logs and LEDs", "UART tool";
 *       docs/notes/flash_debug_semihosting.md "Where output goes".
 */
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
#define LOG_LEVEL	LOG_LEVEL_DBG	//same default as SConstruct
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
	if(level < LOG_LEVEL_ERR || level > LOG_LEVEL)	//unknown level, or more detail than LOG= asks for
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
	if(length < 0)	//encoding error; can't happen with these formats
	{
		return;
	}
	if((size_t)length >= room)	//truncated: length is where the '\0' is
	{
		length = room - 1;
	}

	//The message goes right after the prefix, in what is left of the buffer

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

	//Room for this was kept back above, so the line end is never cut off. No '\0' needed: write()
	//takes a length.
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
