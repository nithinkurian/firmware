/*
 * Message counters and the stack report of the demo application: status.h has the API and
 * what each number in the output means. Counters behind a mutex; the stack numbers come from
 * get_task_stack_usage() of the backend.
 *
 * Docs: src/walkthrough.md "3. What the tasks do"; src/os/rtos/scheduler.md "Stacks" (how the
 *       high-water mark is measured).
 */

#include "status.h"
#include "log.h"
#include <inttypes.h>
#include <stdio.h>

#define STATUS_MAX_TASKS	6		//tasks status_watch_task() can add to the stack report
#define STATUS_LOCK_MS		100		//mutex wait; the holders only copy two numbers
#define STACK_WARN_PERCENT	75		//stack use that gets a warning line

static mutex_handle_t counters_mutex;
static uint32_t messages_sent;		//both protected by counters_mutex
static uint32_t messages_received;

static taskhandle_t watched[STATUS_MAX_TASKS];
static int watched_count;

bool status_init(void)
{
	counters_mutex = create_mutex();
	return counters_mutex != NULL;
}

void status_watch_task(taskhandle_t task)
{
	if(task != NULL && watched_count < STATUS_MAX_TASKS)
	{
		watched[watched_count++] = task;
	}
}

//The usual mutex pattern: take, touch the shared data, give back. If another task held it for
//longer than STATUS_LOCK_MS the update is skipped (and logged) rather than blocking the caller.
static void add_one(uint32_t *counter)
{
	if(take_mutex(counters_mutex, STATUS_LOCK_MS))
	{
		(*counter)++;
		give_mutex(counters_mutex);
	}
	else
	{
		LOG_WRN("status", "counter mutex busy, update lost");
	}
}

void status_count_sent(void)
{
	add_one(&messages_sent);
}

void status_count_received(void)
{
	add_one(&messages_received);
}

//Appends "name used/size (pct%)" for one task to line; returns the new length.
//Also warns about a task that is getting close to the end of its stack.
static size_t append_stack(char *line, size_t length, size_t size, taskhandle_t task)
{
	uint32_t used, stack_size;
	if(!get_task_stack_usage(task, &used, &stack_size) || stack_size == 0)
	{
		return length;
	}
	uint32_t percent = used * 100U / stack_size;
	const char *separator = (length == 0) ? "" : ", ";
	int written = snprintf(line + length, size - length, "%s%s %"PRIu32"/%"PRIu32" (%"PRIu32"%%)",
			separator, get_task_name(task), used, stack_size, percent);
	if(percent >= STACK_WARN_PERCENT)
	{
		LOG_WRN("stack", "%s has used %"PRIu32" of %"PRIu32" bytes (%"PRIu32"%%): give it a bigger stack",
				get_task_name(task), used, stack_size, percent);
	}
	if(written < 0)
	{
		return length;
	}
	//snprintf returns what it wanted to write; stop at the end of the buffer
	length += (size_t)written;
	return (length < size) ? length : size - 1;
}

void status_report(void)
{
	//Copy under the mutex, log outside it: logging takes far longer than the copy
	uint32_t sent = 0, received = 0;
	if(take_mutex(counters_mutex, STATUS_LOCK_MS))
	{
		sent = messages_sent;
		received = messages_received;
		give_mutex(counters_mutex);
	}
	LOG_INF("status", "messages sent=%"PRIu32" received=%"PRIu32, sent, received);

	char line[128];
	size_t length = 0;
	line[0] = '\0';
	for(int i = 0; i < watched_count; i++)
	{
		length = append_stack(line, length, sizeof(line), watched[i]);
	}
	//The timer task exists only once the scheduler runs (FreeRTOS creates it in vTaskStartScheduler)
	taskhandle_t timer_task = get_timer_task();
	if(timer_task != NULL)
	{
		length = append_stack(line, length, sizeof(line), timer_task);
	}

	if(length == 0)
	{
		//Can't change while running, so say it once instead of in every report
		static bool said;
		if(!said)
		{
			LOG_INF("stack", "not measured on %s", get_rtos_name());
			said = true;
		}
	}
	else
	{
		LOG_INF("stack", "%s", line);
	}
}
