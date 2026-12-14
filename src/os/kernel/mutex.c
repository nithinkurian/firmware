/*
 * Mutexes: a semaphore with an owner. Only the owner may give it back, and a task that already
 * owns it gets false instead of deadlocking on itself (not recursive).
 * No priority inheritance: a low priority owner can be preempted by medium priority tasks
 * while a high priority task waits (priority inversion). FreeRTOS mutexes do inherit.
 * API: rtos.h. Used by status.c to protect the message counters.
 *
 * Docs: queue.c (the wait loop); src/os/rtos/scheduler.md "Known limitations" (priority inheritance
 *       is listed as an exercise).
 */

#include "kernel.h"
#include "log.h"
#include <stdlib.h>

typedef struct
{
	kernel_task_t *owner;	//NULL when free
} mutex_t;

mutex_handle_t create_mutex(void)
{
	if(!rtos_require_create_allowed("create_mutex"))
	{
		return NULL;
	}
	mutex_t *mutex = malloc(sizeof(mutex_t));
	if(mutex == NULL)
	{
		LOG_ERR("mutex", "create: out of heap");
		return NULL;
	}
	mutex->owner = NULL;
	return mutex;
}

bool take_mutex(mutex_handle_t handle, uint32_t ms)
{
	mutex_t *mutex = handle;
	kernel_task_t *self = port_current_task();
	if(mutex == NULL || self == NULL)
	{
		kernel_fatal("take_mutex: NULL handle or not called from a task");
	}
	kernel_timeout_t timeout;
	kernel_timeout_start(&timeout, get_rtos_tick_count(), kernel_ms_to_ticks(ms));

	port_enter_critical();
	if(mutex->owner == self)
	{
		//Waiting would never end: only self could give it back. Logged after leaving the critical
		//section: with interrupts off the UART is polled, and a line takes milliseconds.
		port_exit_critical();
		LOG_ERR("mutex", "%s took a mutex it already holds", self->name);
		return false;
	}
	while(mutex->owner != NULL)	//owned by another task: wait for its give_mutex()
	{
		if(!kernel_wait(mutex, &timeout))
		{
			port_exit_critical();
			return false;
		}
	}
	mutex->owner = self;
	port_exit_critical();
	return true;
}

bool give_mutex(mutex_handle_t handle)
{
	mutex_t *mutex = handle;
	kernel_task_t *self = port_current_task();
	if(mutex == NULL)
	{
		kernel_fatal("give_mutex: NULL handle");
	}
	bool given = false;
	port_enter_critical();
	if(mutex->owner == self)	//a give from any other task (or a second give) is refused
	{
		mutex->owner = NULL;
		port_wake(mutex);	//every waiter re-checks; the first to run takes it
		given = true;
	}
	port_exit_critical();
	return given;
}
