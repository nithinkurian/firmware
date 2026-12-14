#ifndef KERNEL_H_
#define KERNEL_H_

/*
 * Kernel objects shared by the backends that do their own scheduling (rtos, pthread): queues,
 * semaphores, mutexes, notifications, delays and software timers live once in src/os/kernel/,
 * on top of the small port below. Each backend implements the port in its task_scheduler.c.
 * FreeRTOS (src/os/free) wraps its own objects instead and doesn't use this.
 *
 * Port rules:
 * - Kernel state is only read or written between port_enter_critical() and port_exit_critical().
 * - port_wait() is called inside exactly one level of critical section. It leaves the critical
 *   section while the task sleeps and enters it again before returning.
 * - port_wait() may return before the object changed (another object was woken, spurious wake-up),
 *   so callers re-check their condition in a loop and wait again for the time that is left.
 * - Only tasks block; nothing here may be called from an interrupt handler, except
 *   notify_task_setbit_from_isr() (notification.c), which doesn't wait.
 *
 * Docs: src/walkthrough.md "5. How a queue send works"; src/os/rtos/scheduler.md "Layers",
 *       "Timeouts and the tick wrap", "Critical sections".
 */

#include "rtos.h"
#include <stddef.h>

//Tick rate of every backend: one tick per ms, so ticks and ms are the same number
#define TICK_HZ				1000U
//port_wait() ticks value for "no time limit"; the same number as RTOS_WAIT_FOREVER
#define KERNEL_WAIT_FOREVER	RTOS_WAIT_FOREVER

//First member of every backend's TCB, so a taskhandle_t can be used as a kernel_task_t *
typedef struct
{
	const char *name;
	uint8_t priority;
	uint32_t notify_value;
	bool notify_pending;
} kernel_task_t;

//Kernel lock: no other task (and on the board no interrupt) runs between these two.
//Board: PRIMASK, nests. pthread: one error-checking mutex, doesn't nest.
void port_enter_critical(void);
void port_exit_critical(void);
//Sleep until port_wake(object) or for at most ticks (KERNEL_WAIT_FOREVER: no limit).
//object NULL: only the timeout wakes the task (plain delay).
void port_wait(const void *object, uint32_t ticks);
//Make every task waiting on object ready again
void port_wake(const void *object);
//NULL when not called from a task
kernel_task_t *port_current_task(void);

//The kernel part of a task's TCB (see kernel_task_t)
static inline kernel_task_t *kernel_task(taskhandle_t handle)
{
	return (kernel_task_t *)handle;
}

//rtos.h times are ms, port_wait() takes ticks; RTOS_WAIT_FOREVER stays "forever".
//64-bit intermediate: ms * TICK_HZ would overflow 32 bits for waits above ~71 minutes.
static inline uint32_t kernel_ms_to_ticks(uint32_t ms)
{
	if(ms == RTOS_WAIT_FOREVER)
	{
		return KERNEL_WAIT_FOREVER;
	}
	return (uint32_t)(((uint64_t)ms * TICK_HZ) / 1000U);
}

/*
 * Timeouts never compare absolute tick values. The 32-bit tick counter wraps after 2^32 ms
 * (49.7 days); "deadline <= now" is wrong around the wrap, while the elapsed time now - start
 * is right across it because unsigned subtraction is modulo 2^32.
 */
typedef struct
{
	uint32_t start;
	uint32_t ticks;
} kernel_timeout_t;

//A timeout of ticks counted from tick start (usually get_rtos_tick_count(); a timer's last expiry)
static inline void kernel_timeout_start(kernel_timeout_t *timeout, uint32_t start, uint32_t ticks)
{
	timeout->start = start;
	timeout->ticks = ticks;
}

//Ticks left, 0 once the timeout has passed
static inline uint32_t kernel_timeout_left(const kernel_timeout_t *timeout)
{
	if(timeout->ticks == KERNEL_WAIT_FOREVER)
	{
		return KERNEL_WAIT_FOREVER;
	}
	uint32_t elapsed = get_rtos_tick_count() - timeout->start;
	return (elapsed >= timeout->ticks) ? 0U : (timeout->ticks - elapsed);
}

//Inside the critical section: waits on object for the time left. False when the time is up,
//true when woken (the caller checks its condition again).
static inline bool kernel_wait(const void *object, const kernel_timeout_t *timeout)
{
	uint32_t left = kernel_timeout_left(timeout);
	if(left == 0U)
	{
		return false;
	}
	port_wait(object, left);
	return true;
}

//Logs and stops: a bug in the caller (bad handle, out of objects). Never returns.
void kernel_fatal(const char *what) __attribute__((noreturn));

//Software timer manager task, created by each backend's run_scheduler()
void timer_manager(void *parameters);

#endif /* KERNEL_H_ */
