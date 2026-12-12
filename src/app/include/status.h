#ifndef STATUS_H
#define STATUS_H

/*
 * Health report of the demo application, logged every TIMER_PERIOD_MS by the timer callback:
 *
 *   00:00:05.001 I status : messages sent=1 received=0
 *   00:00:05.001 I stack  : blink 912/2048 (44%), notify 840/2048 (41%), rx 1004/2048 (49%), timer 1144/2048 (55%)
 *
 * "912/2048" means the blink task has needed at most 912 bytes of its 2048-byte stack so far
 * (the high-water mark, see get_task_stack_usage() in rtos.h). The number only grows. When a task
 * passes STACK_WARN_PERCENT a warning line names it: give it a bigger stack before it overflows.
 * On the PC (pthread) stacks are not measured and the line says so.
 *
 * The counters are written by two tasks (timer callback and rx task) and read by the report,
 * so they sit behind a mutex: this is the demo's mutex user.
 * Implemented in src/app/status.c.
 *
 * Docs: docs/guides/console.md "Log lines"; src/os/rtos/scheduler.md "Stacks".
 */

#include "rtos.h"

//Call once before run_scheduler(); false if the mutex could not be created
bool status_init(void);
//Adds a task to the stack report (up to STATUS_MAX_TASKS); the timer task is always included
void status_watch_task(taskhandle_t task);
//One more message sent (timer callback) / received (rx task). Take the mutex; if it stays busy
//for 100 ms the count is skipped with a warning rather than blocking the caller.
void status_count_sent(void);
void status_count_received(void);
//Logs the two lines above; call from a task (it takes the mutex)
void status_report(void);

#endif // STATUS_H
