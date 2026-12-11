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
 * ANSI colours. Both are applied in log.c, so changing them only rebuilds the common library.
 * Usable from tasks, from main() before the scheduler, and from fault handlers.
 *
 * Docs: src/README.md "4. How a log line gets out"; readme.md "Logs and LEDs", "UART tool".
 */

#define LOG_LEVEL_ERR	1
#define LOG_LEVEL_WRN	2
#define LOG_LEVEL_INF	3
#define LOG_LEVEL_DBG	4

void log_write(int level, const char *tag, const char *format, ...) __attribute__((format(printf, 3, 4)));

#define LOG_ERR(tag, ...)	log_write(LOG_LEVEL_ERR, tag, __VA_ARGS__)
#define LOG_WRN(tag, ...)	log_write(LOG_LEVEL_WRN, tag, __VA_ARGS__)
#define LOG_INF(tag, ...)	log_write(LOG_LEVEL_INF, tag, __VA_ARGS__)
#define LOG_DBG(tag, ...)	log_write(LOG_LEVEL_DBG, tag, __VA_ARGS__)

#endif // LOG_H
