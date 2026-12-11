#ifndef TASK_SCHEDULER_H_
#define TASK_SCHEDULER_H_

/*
 * pthread backend internals: the TCB of a task (one host thread each). Private to src/os/pthread.
 *
 * Docs: ../task_scheduler.c header; docs/design/custom_rtos.md "Tasks and TCBs" (same slot layout).
 */

#include <pthread.h>
#include "kernel.h"

#define MAX_TASKS			8	//same slots as the custom RTOS (slot 0 unused)

typedef struct
{
	kernel_task_t k;	//first member: a taskhandle_t points here
	void (*task_handler)(void* parameters);
	pthread_t thread;
}TCB_t;

#endif /* TASK_SCHEDULER_H_ */
