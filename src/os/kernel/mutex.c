/*
 * Mutexes: a semaphore with an owner. Only the owner may give it back, and a task that already
 * owns it gets false instead of deadlocking on itself (not recursive).
 * No priority inheritance: a low priority owner can be preempted by medium priority tasks
 * while a high priority task waits (priority inversion). FreeRTOS mutexes do inherit.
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
		port_exit_critical();
		LOG_ERR("mutex", "%s took a mutex it already holds", self->name);
		return false;
	}
	while(mutex->owner != NULL)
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
	if(mutex->owner == self)
	{
		mutex->owner = NULL;
		port_wake(mutex);
		given = true;
	}
	port_exit_critical();
	return given;
}
