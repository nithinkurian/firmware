#ifndef TIMEOUT_LIST_H_
#define TIMEOUT_LIST_H_

/*
 * The custom RTOS's list of tasks blocked with a timeout, sorted by wake tick, soonest first.
 * SysTick only looks at the head: O(1) on a tick where nobody wakes, instead of checking every
 * task. Inserting walks the list (O(tasks)), but that happens once per blocking call, not per tick.
 * Plain C with no RTOS dependency, so test/test_timeout_list.c runs it on the PC.
 *
 * Wrap safety: entries are ordered by ticks left (wake_tick - now, unsigned), never by comparing
 * wake ticks directly. That order is right across the 2^32 wrap as long as every entry is still in
 * the future, which holds because the tick only ever advances by 1 and pop_due() removes each
 * entry on the exact tick it is due.
 *
 * Callers keep the list consistent: in the custom RTOS every call is inside a critical section
 * (PRIMASK) or in SysTick_Handler, which PRIMASK masks.
 *
 * Docs: docs/notes/custom_rtos.md "Timeouts and the tick wrap".
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

//Embedded in each TCB; the list links these, and the scheduler maps one back to its TCB
typedef struct timeout_node
{
	struct timeout_node *next;
	uint32_t wake_tick;
	bool listed;
} timeout_node_t;

static inline uint32_t timeout_ticks_left(const timeout_node_t *node, uint32_t now)
{
	return node->wake_tick - now;
}

//ticks >= 1 (a 0 timeout never blocks). Equal wake ticks keep their insertion order.
static inline void timeout_list_insert(timeout_node_t **head, timeout_node_t *node, uint32_t now, uint32_t ticks)
{
	if(ticks == 0U)
	{
		ticks = 1U;
	}
	node->wake_tick = now + ticks;
	timeout_node_t **link = head;
	while(*link != NULL && timeout_ticks_left(*link, now) <= ticks)
	{
		link = &(*link)->next;
	}
	node->next = *link;
	*link = node;
	node->listed = true;
}

//For a task woken before its timeout. Does nothing if the node isn't listed.
static inline void timeout_list_remove(timeout_node_t **head, timeout_node_t *node)
{
	if(!node->listed)
	{
		return;
	}
	for(timeout_node_t **link = head; *link != NULL; link = &(*link)->next)
	{
		if(*link == node)
		{
			*link = node->next;
			break;
		}
	}
	node->next = NULL;
	node->listed = false;
}

//The head if it is due at now (taken off the list), otherwise NULL. Call until NULL every tick.
static inline timeout_node_t *timeout_list_pop_due(timeout_node_t **head, uint32_t now)
{
	timeout_node_t *node = *head;
	if(node == NULL || node->wake_tick != now)
	{
		return NULL;
	}
	*head = node->next;
	node->next = NULL;
	node->listed = false;
	return node;
}

#endif /* TIMEOUT_LIST_H_ */
