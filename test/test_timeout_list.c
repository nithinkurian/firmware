/*
 * Host test for the custom RTOS's sorted timeout list (src/os/rtos/include/timeout_list.h): order,
 * ties, early removal, popping only on the exact tick, and the 32-bit tick wrap. The tick is
 * stepped one at a time, like SysTick does.
 *   gcc -Wall -Isrc/os/rtos/include test/test_timeout_list.c -o /tmp/t && /tmp/t
 */

#include "timeout_list.h"
#include <stdio.h>

static int failures;
#define CHECK(cond) do { if(!(cond)) { printf("FAIL line %d: %s\n", __LINE__, #cond); failures++; } } while(0)

static timeout_node_t *head;
static timeout_node_t nodes[5];
static uint32_t now;

//Advances the tick once and returns how many nodes were due on it, in order into woke[]
static int tick(timeout_node_t **woke)
{
	now++;
	int count = 0;
	timeout_node_t *node;
	while((node = timeout_list_pop_due(&head, now)) != NULL)
	{
		woke[count++] = node;
	}
	return count;
}

//Steps until something wakes (at most limit ticks); returns the ticks taken
static uint32_t run_until_wake(timeout_node_t **woke, int *count, uint32_t limit)
{
	for(uint32_t steps = 1; steps <= limit; steps++)
	{
		*count = tick(woke);
		if(*count > 0)
		{
			return steps;
		}
	}
	return 0;
}

int main(void)
{
	timeout_node_t *woke[5];
	int count;

	//Inserted out of order, woken in order of their timeouts, each on its exact tick
	now = 1000;
	head = NULL;
	timeout_list_insert(&head, &nodes[0], now, 30);
	timeout_list_insert(&head, &nodes[1], now, 10);
	timeout_list_insert(&head, &nodes[2], now, 20);
	CHECK(head == &nodes[1]);
	CHECK(run_until_wake(woke, &count, 100) == 10 && count == 1 && woke[0] == &nodes[1]);
	CHECK(run_until_wake(woke, &count, 100) == 10 && count == 1 && woke[0] == &nodes[2]);
	CHECK(run_until_wake(woke, &count, 100) == 10 && count == 1 && woke[0] == &nodes[0]);
	CHECK(head == NULL);
	CHECK(!nodes[0].listed && !nodes[1].listed && !nodes[2].listed);

	//Same wake tick: both wake on that tick, first inserted first
	now = 5000;
	timeout_list_insert(&head, &nodes[0], now, 5);
	timeout_list_insert(&head, &nodes[1], now, 5);
	CHECK(run_until_wake(woke, &count, 100) == 5 && count == 2 && woke[0] == &nodes[0] && woke[1] == &nodes[1]);

	//A later insert with a shorter time left goes in front, measured from its own now
	now = 7000;
	timeout_list_insert(&head, &nodes[0], now, 50);
	now += 40;	//10 left for node 0
	timeout_list_insert(&head, &nodes[1], now, 5);
	timeout_list_insert(&head, &nodes[2], now, 15);
	CHECK(head == &nodes[1] && nodes[1].next == &nodes[0] && nodes[0].next == &nodes[2]);
	CHECK(run_until_wake(woke, &count, 100) == 5 && woke[0] == &nodes[1]);
	CHECK(run_until_wake(woke, &count, 100) == 5 && woke[0] == &nodes[0]);
	CHECK(run_until_wake(woke, &count, 100) == 5 && woke[0] == &nodes[2]);

	//Removed before its timeout (woken by port_wake): never pops; removing twice is harmless
	now = 9000;
	timeout_list_insert(&head, &nodes[0], now, 10);
	timeout_list_insert(&head, &nodes[1], now, 20);
	timeout_list_remove(&head, &nodes[0]);
	timeout_list_remove(&head, &nodes[0]);
	CHECK(!nodes[0].listed && head == &nodes[1]);
	CHECK(run_until_wake(woke, &count, 100) == 20 && count == 1 && woke[0] == &nodes[1]);
	timeout_list_insert(&head, &nodes[0], now, 10);
	timeout_list_insert(&head, &nodes[1], now, 20);
	timeout_list_remove(&head, &nodes[1]);	//removing the tail
	CHECK(head == &nodes[0] && nodes[0].next == NULL);
	CHECK(run_until_wake(woke, &count, 100) == 10 && woke[0] == &nodes[0]);

	//Across the wrap: wake ticks past 2^32 sort after ones just before it, not before them
	now = UINT32_MAX - 5;
	timeout_list_insert(&head, &nodes[0], now, 20);	//wakes at 14, after the wrap
	timeout_list_insert(&head, &nodes[1], now, 3);	//wakes at UINT32_MAX - 2
	timeout_list_insert(&head, &nodes[2], now, 10);	//wakes at 4
	CHECK(head == &nodes[1] && nodes[1].next == &nodes[2] && nodes[2].next == &nodes[0]);
	CHECK(run_until_wake(woke, &count, 100) == 3 && woke[0] == &nodes[1] && now == UINT32_MAX - 2);
	CHECK(run_until_wake(woke, &count, 100) == 7 && woke[0] == &nodes[2] && now == 4);
	CHECK(run_until_wake(woke, &count, 100) == 10 && woke[0] == &nodes[0] && now == 14);

	//Inserted after the wrap next to an entry from before it
	now = UINT32_MAX - 1;
	timeout_list_insert(&head, &nodes[0], now, 10);	//wakes at 8
	now = 2;	//4 ticks later, across the wrap (nothing was due in between)
	timeout_list_insert(&head, &nodes[1], now, 3);	//wakes at 5, before node 0
	CHECK(head == &nodes[1]);
	CHECK(run_until_wake(woke, &count, 100) == 3 && woke[0] == &nodes[1]);
	CHECK(run_until_wake(woke, &count, 100) == 3 && woke[0] == &nodes[0]);

	//Longest possible timeout (one tick short of KERNEL_WAIT_FOREVER) sorts last
	now = 123;
	timeout_list_insert(&head, &nodes[0], now, UINT32_MAX - 1);
	timeout_list_insert(&head, &nodes[1], now, 1);
	CHECK(head == &nodes[1] && nodes[1].next == &nodes[0]);
	CHECK(tick(woke) == 1 && woke[0] == &nodes[1]);
	timeout_list_remove(&head, &nodes[0]);

	//0 ticks is treated as 1, so the entry still pops (never left behind in the past)
	timeout_list_insert(&head, &nodes[0], now, 0);
	CHECK(tick(woke) == 1 && woke[0] == &nodes[0] && head == NULL);

	printf(failures ? "%d failure(s)\n" : "timeout list tests passed\n", failures);
	return failures ? 1 : 0;
}
