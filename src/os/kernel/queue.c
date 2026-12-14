/*
 * Fixed-size item queue on a ring buffer, also used for semaphores (semaphore.c).
 * A task that finds the queue full (send) or empty (receive) waits on the queue; every send and
 * receive wakes the waiters, which then check again.
 * API: rtos.h. Built into the custom RTOS (h7-rtos) and pthread (pc) backends, not FreeRTOS.
 *
 * Docs: src/walkthrough.md "5. How a queue send works"; kernel.h for the port rules;
 *       src/os/rtos/scheduler.md "Layers".
 */

#include "kernel.h"
#include "log.h"
#include <stdlib.h>
#include <string.h>

typedef struct
{
	uint8_t *buffer;
	uint32_t length;	//items
	uint32_t item_size;	//bytes
	uint32_t head;		//next slot to write
	uint32_t tail;		//next slot to read
	uint32_t count;		//items in the queue
} queue_t;

queuehandle_t create_queue(const uint32_t queue_length,const uint32_t item_size)
{
	if(!rtos_require_create_allowed("create_queue"))
	{
		return NULL;
	}
	if(queue_length == 0 || item_size == 0)
	{
		LOG_ERR("queue", "create: length and item size must be > 0");
		return NULL;
	}
	//newlib malloc; on the board the heap is in AXI SRAM after .bss (_sbrk in syscalls.c)
	//One allocation: the queue_t header, directly followed by the storage for the items
	queue_t *queue = malloc(sizeof(queue_t) + queue_length * item_size);
	if(queue == NULL)
	{
		LOG_ERR("queue", "create: out of heap");
		return NULL;
	}
	queue->buffer = (uint8_t *)(queue + 1);	//first byte after the header
	queue->length = queue_length;
	queue->item_size = item_size;
	queue->head = 0;
	queue->tail = 0;
	queue->count = 0;
	return queue;
}

/*
 * Every blocking call in src/os/kernel has the same shape as send_to_queue():
 *
 *   start the timeout                  remembers "now" and how long the caller is willing to wait
 *   enter the critical section         from here no other task or tick can change the object
 *   while(the object isn't ready)      full queue, empty queue, count 0, mutex owned...
 *       kernel_wait(object, timeout)   sleeps; false = the time is up, so give up
 *   change the object                  copy the item, take the count, become the owner...
 *   port_wake(object)                  tasks waiting for the opposite condition check again
 *   leave the critical section
 *
 * The while (not an if) matters: being woken only means "something changed", and another task may
 * have got there first, so the condition is checked again every time.
 */
bool send_to_queue(queuehandle_t handle,void * data, uint32_t ms)
{
	queue_t *queue = handle;
	if(queue == NULL || data == NULL)
	{
		kernel_fatal("send_to_queue: NULL queue or data");
	}
	kernel_timeout_t timeout;
	kernel_timeout_start(&timeout, get_rtos_tick_count(), kernel_ms_to_ticks(ms));

	port_enter_critical();
	while(queue->count == queue->length)	//full: wait for a receive to make room
	{
		if(!kernel_wait(queue, &timeout))
		{
			port_exit_critical();
			return false;
		}
	}
	//Item goes into the slot at head; head wraps to 0 after the last slot (ring buffer)
	memcpy(queue->buffer + queue->head * queue->item_size, data, queue->item_size);
	queue->head = (queue->head + 1U) % queue->length;
	queue->count++;
	port_wake(queue);	//a receiver waiting on the empty queue can go now
	port_exit_critical();
	return true;
}

bool receive_from_queue(queuehandle_t handle,void * data, uint32_t ms)
{
	queue_t *queue = handle;
	if(queue == NULL || data == NULL)
	{
		kernel_fatal("receive_from_queue: NULL queue or data");
	}
	kernel_timeout_t timeout;
	kernel_timeout_start(&timeout, get_rtos_tick_count(), kernel_ms_to_ticks(ms));

	port_enter_critical();
	while(queue->count == 0)	//empty: wait for a send
	{
		if(!kernel_wait(queue, &timeout))
		{
			port_exit_critical();
			return false;
		}
	}
	//Oldest item is at tail (first in, first out)
	memcpy(data, queue->buffer + queue->tail * queue->item_size, queue->item_size);
	queue->tail = (queue->tail + 1U) % queue->length;
	queue->count--;
	port_wake(queue);	//a sender waiting on the full queue can go now
	port_exit_critical();
	return true;
}
