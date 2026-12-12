#ifndef LOG_H
#define LOG_H

/*
 * One log line per call, same format on every target and backend:
 *
 *   00:00:11.000 I rx     : got "Welcome to queue" (16 bytes)
 *   <time since start> <level> <tag> : <message>
 *
 * The macro adds the colour, the tick, the level letter and the "\r\n", so format strings
 * carry only the message. LOG_ERR also turns on the red LED (errors only, stays on).
 *
 * Levels: ERR something is broken, WRN unexpected but handled, INF what happened (a few lines
 * per message), DBG the detail behind it (task start, every notification, LED and IRQ events).
 *
 * Build options (scons): LOG=err|wrn|inf|dbg sets the level (default dbg), COLOUR=0 drops the
 * ANSI colours. Both are applied in log.c, so changing them only rebuilds the app and services libraries.
 * Usable from tasks, from main() before the scheduler, and from fault handlers.
 *
 * Docs: src/walkthrough.md "4. How a log line gets out"; docs/guides/console.md "Log lines", "UART tool".
 */

//Level numbers: a line is printed when its level <= the LOG= level
#define LOG_LEVEL_ERR	1
#define LOG_LEVEL_WRN	2
#define LOG_LEVEL_INF	3
#define LOG_LEVEL_DBG	4

//Formats one line (printf-style format and arguments) and writes it in a single write().
//tag: up to 6 characters, padded so the messages line up. Lines longer than about 160
//characters are cut. Use the macros below rather than calling this directly.
//The format attribute lets the compiler check the arguments against the format string.
void log_write(int level, const char *tag, const char *format, ...) __attribute__((format(printf, 3, 4)));

//LOG_INF("rx", "got %u bytes", n): tag first, then a printf format and its arguments, no "\n"
#define LOG_ERR(tag, ...)	log_write(LOG_LEVEL_ERR, tag, __VA_ARGS__)
#define LOG_WRN(tag, ...)	log_write(LOG_LEVEL_WRN, tag, __VA_ARGS__)
#define LOG_INF(tag, ...)	log_write(LOG_LEVEL_INF, tag, __VA_ARGS__)
#define LOG_DBG(tag, ...)	log_write(LOG_LEVEL_DBG, tag, __VA_ARGS__)

#endif // LOG_H
