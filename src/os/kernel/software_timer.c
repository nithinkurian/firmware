/*
 * Software timers, run by the timer manager task (created by run_scheduler, priority RTOS_PRIORITY_MAX).
 *
 * The timer manager waits on the timer table until the earliest expiry, runs that timer's callback
 * outside the critical section (callbacks may use the RTOS API, but must not block for long),
 * re-arms auto-reload timers and waits again. Creating a timer wakes it to recompute the expiry.
 * API: rtos.h. Used by main.c (created before run_scheduler): the 5 s timer that sends to the
 * queue and logs the status lines.
 *
 * Docs: kernel.h (kernel_timeout_t, why times are compared as "elapsed" and not as deadlines);
 *       src/os/rtos/scheduler.md "Timeouts and the tick wrap".
 */

#include "kernel.h"
#include "log.h"
#include <stddef.h>

#define MAX_TIMERS 4

typedef struct
{
	bool used;
	bool auto_reload;
	uint32_t period;	//ticks
	uint32_t start;		//tick the current period started at
	void (*callback)( timerhandle_t timer_handle );
} software_timer_t;

static software_timer_t timers[MAX_TIMERS];

timerhandle_t create_and_start_software_timer(uint32_t ms,bool auto_reload,void callback( timerhandle_t timer_handle ))
{
	if(!rtos_require_create_allowed("create_and_start_software_timer"))
	{
		return NULL;
	}
	if(callback == NULL || ms == 0)
	{
		LOG_ERR("swtmr", "create: need a callback and a period > 0");
		return NULL;
	}
	software_timer_t *timer = NULL;
	port_enter_critical();
	for(int i = 0; i < MAX_TIMERS; i++)
	{
		if(!timers[i].used)
		{
			timer = &timers[i];
			timer->used = true;
			timer->auto_reload = auto_reload;
			timer->period = kernel_ms_to_ticks(ms);
			timer->start = get_rtos_tick_count();
			timer->callback = callback;
			port_wake(timers);	//the manager may be sleeping for longer than this timer's period
			break;
		}
	}
	port_exit_critical();
	if(timer == NULL)
	{
		LOG_ERR("swtmr", "no free software timer, increase MAX_TIMERS");
	}
	return timer;
}

//Inside the critical section: the used timer with the fewest ticks left (0 = due), or NULL
static software_timer_t *next_timer(uint32_t *ticks_left)
{
	software_timer_t *next = NULL;
	for(int i = 0; i < MAX_TIMERS; i++)
	{
		if(timers[i].used)
		{
			kernel_timeout_t timeout;
			kernel_timeout_start(&timeout, timers[i].start, timers[i].period);
			uint32_t left = kernel_timeout_left(&timeout);
			if(next == NULL || left < *ticks_left)
			{
				next = &timers[i];
				*ticks_left = left;
			}
		}
	}
	return next;
}

//The loop runs inside the critical section and only leaves it to sleep (in port_wait) or to run
//a callback. Every port_wait is followed by "continue": whatever woke it (expiry or a new timer),
//the earliest timer is looked up again.
void timer_manager(void* parameters)
{
	LOG_DBG("swtmr", "timer manager running");
	port_enter_critical();
	while(1)
	{
		uint32_t ticks_left = 0;
		software_timer_t *timer = next_timer(&ticks_left);
		if(timer == NULL)
		{
			port_wait(timers, KERNEL_WAIT_FOREVER);	//no timers: sleep until one is created
			continue;
		}
		if(ticks_left > 0)
		{
			port_wait(timers, ticks_left);	//sleep until the earliest one is due
			continue;
		}

		//Due. Update the timer before running the callback, so the table is consistent while the
		//callback runs (it may create a timer, which takes the critical section).
		void (*callback)(timerhandle_t) = timer->callback;
		if(timer->auto_reload)
		{
			timer->start += timer->period;	//from the expiry, not from now: no drift
		}
		else
		{
			timer->used = false;
		}
		port_exit_critical();
		callback(timer);
		port_enter_critical();
	}
}
