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
 * Docs: src/README.md "4. How a log line gets out"; docs/guides/logs.md "Log lines", "UART tool";
 *       docs/guides/flashing_and_debugging.md "Where output goes".
 */
#include "log.h"
#include "led.h"
#include "rtos.h"
#include "print_colour.h"
#include <inttypes.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#ifndef LOG_LEVEL
#define LOG_LEVEL	LOG_LEVEL_DBG	//same default as SConstruct
#endif

//1: ANSI colours in every line; COLOUR=0 in SConstruct sets 0
#ifndef LOG_COLOUR
#define LOG_COLOUR	1
#endif

#define LOG_LINE_MAX	192		//room for the colour codes too, about 30 bytes per line

//Indexed by LOG_LEVEL_*; index 0 is unused. The colour tables below are indexed the same way.
static const char level_letter[] = {'?', 'E', 'W', 'I', 'D'};

#if LOG_COLOUR
//Each field has its own colour, so the eye finds what it is looking for:
//  time and " : "  dark gray, they are the same on every line
//  level letter    bold red E, bold yellow W, bold green I, gray D
//  tag             one colour per tag (tag_colour), so one task's lines can be followed down the
//                  screen, debug lines included
//  message         bold red for errors, yellow for warnings, normal for info, gray for debug, so
//                  debug lines stay in the background and problems stand out
//Red, yellow and green mean the level, so tags get other colours.
//Boot lines (the banner: board, RTOS, build, reset cause, clock) are white on yellow, tag and
//message, so a restart is easy to spot when scrolling back.
static const char * const letter_colour[]  = {"", BOLD_RED, BOLD_YELLOW,   BOLD_GREEN,   DARK_GRAY_COLOUR};
static const char * const message_colour[] = {"", BOLD_RED, YELLOW_COLOUR, RESET_COLOUR, DARK_GRAY_COLOUR};
static const char * const tag_palette[] = {
	TEAL_COLOUR, BRIGHT_TEAL, BLUE_COLOUR, BRIGHT_BLUE, PURPLE_COLOUR, BRIGHT_PURPLE, BOLD_WHITE,
};
#define TIME_COLOUR	DARK_GRAY_COLOUR		//timestamp and the " : " separator
#define LINE_END	RESET_COLOUR "\r\n"		//colours end with the line, so nothing leaks into the next
#define BOOT_TAG	"boot"					//tag of main()'s banner lines
#define BOOT_COLOUR	WHITE_ON_YELLOW

//Info lines tagged "boot"; an error from main() with that tag stays red
static bool is_boot_line(int level, const char *tag)
{
	return level == LOG_LEVEL_INF && strcmp(tag, BOOT_TAG) == 0;
}

//The same tag always gets the same colour. A hash instead of a table, so a new tag needs no
//change here; the multiplier gives the tags of the demo application different colours.
static const char *tag_colour(int level, const char *tag)
{
	if(is_boot_line(level, tag))
	{
		return BOOT_COLOUR;
	}
	uint32_t hash = 0;
	for(const char *c = tag; *c != '\0'; c++)
	{
		hash = hash * 37U + (uint8_t)*c;
	}
	return tag_palette[hash % (sizeof(tag_palette) / sizeof(tag_palette[0]))];
}

//Colour of the message part of the line
static const char *text_colour(int level, const char *tag)
{
	return is_boot_line(level, tag) ? BOOT_COLOUR : message_colour[level];
}
#else
//COLOUR=0: the same names, all empty, so log_write() has no #if of its own
static const char * const letter_colour[]  = {"", "", "", "", ""};
#define TIME_COLOUR	""
#define LINE_END	"\r\n"

static const char *tag_colour(int level, const char *tag)
{
	(void)level;
	(void)tag;
	return "";
}

static const char *text_colour(int level, const char *tag)
{
	(void)level;
	(void)tag;
	return "";
}
#endif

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
	int length = snprintf(line, room, TIME_COLOUR "%02"PRIu32":%02"PRIu32":%02"PRIu32".%03"PRIu32" %s%c %s%-6s" TIME_COLOUR " : %s",
			seconds / 3600U, (seconds / 60U) % 60U, seconds % 60U, ms % 1000U,
			letter_colour[level], level_letter[level], tag_colour(level, tag), tag, text_colour(level, tag));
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
