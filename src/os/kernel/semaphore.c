/*
 * Counting semaphores: give increments the count up to max_count without waiting, take waits
 * while the count is 0. A binary semaphore is a counting semaphore with max_count 1.
 * API: rtos.h. Used by main.c (blink_semaphore: one long LED blink per give).
 *
 * Docs: queue.c (the wait loop shared by every blocking call); kernel.h for the port rules.
 */

#include "kernel.h"
#include "log.h"
#include <stdlib.h>

typedef struct
{
	uint32_t count;
	uint32_t max_count;
} semaphore_t;

semaphore_handle_t create_counting_semaphore(uint32_t max_count,uint32_t initial_count)
{
	if(!rtos_require_create_allowed("create_counting_semaphore"))
	{
		return NULL;
	}
	if(max_count == 0 || initial_count > max_count)
	{
		LOG_ERR("sem", "create: need 0 < max_count and initial_count <= max_count");
		return NULL;
	}
	semaphore_t *semaphore = malloc(sizeof(semaphore_t));
	if(semaphore == NULL)
	{
		LOG_ERR("sem", "create: out of heap");
		return NULL;
	}
	semaphore->count = initial_count;
	semaphore->max_count = max_count;
	return semaphore;
}

semaphore_handle_t create_binary_semaphore(void)
{
	return create_counting_semaphore(1, 0);
}

bool take_semaphore(semaphore_handle_t handle,uint32_t ms)
{
	semaphore_t *semaphore = handle;
	if(semaphore == NULL)
	{
		kernel_fatal("take_semaphore: NULL handle");
	}
	kernel_timeout_t timeout;
	kernel_timeout_start(&timeout, get_rtos_tick_count(), kernel_ms_to_ticks(ms));

	//Same check-wait-recheck loop as send_to_queue() (queue.c explains it)
	port_enter_critical();
	while(semaphore->count == 0)
	{
		if(!kernel_wait(semaphore, &timeout))
		{
			port_exit_critical();
			return false;
		}
	}
	semaphore->count--;
	port_exit_critical();
	return true;
}

//Never waits: at max_count the give is refused (false), like a full queue with timeout 0
bool give_semaphore(semaphore_handle_t handle)
{
	semaphore_t *semaphore = handle;
	if(semaphore == NULL)
	{
		kernel_fatal("give_semaphore: NULL handle");
	}
	bool given = false;
	port_enter_critical();
	if(semaphore->count < semaphore->max_count)
	{
		semaphore->count++;
		port_wake(semaphore);	//a task blocked in take_semaphore() checks the count again
		given = true;
	}
	port_exit_critical();
	return given;
}
