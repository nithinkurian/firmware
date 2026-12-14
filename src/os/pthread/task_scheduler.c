/*
 * pthread backend: every task is a host thread, scheduled by the host OS (priorities ignored).
 *
 * Port for src/os/kernel (see kernel.h): one mutex is the critical section, like PRIMASK on the
 * board, and one condition variable is the "scheduler". port_wait() sleeps on it, port_wake()
 * wakes every sleeper and each checks its own condition again (kernel.h allows such wake-ups).
 * Slots match the custom RTOS where it matters: slot 1 is the timer manager, user tasks from 2.
 * There is no idle task: the host idles by itself.
 * Target pc. Lets the application and the kernel objects run and be debugged on the PC.
 *
 * Docs: src/walkthrough.md "5. How a queue send works" (last paragraph); kernel.h for the port rules;
 *       docs/reference/gdb/pc_executable_debug.txt; man pthread_cond_timedwait.
 */

#define _GNU_SOURCE	//pthread_setname_np
#include "rtos.h"
#include "hal_cpu.h"
#include "log.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <errno.h>
#include "task_scheduler.h"

#define TIMER_SLOT	1U	//user_tasks[] slot of the timer manager (slot 0 unused, as the idle slot on the board)

static TCB_t user_tasks[MAX_TASKS];
static uint32_t next_task_index = 2;	//next free slot for create_task()

//Error checking: entering twice from the same thread fails (EDEADLK) instead of hanging silently
static pthread_mutex_t kernel_lock;
static pthread_cond_t kernel_cond;
//__thread: every thread has its own copy, so this is "the TCB of the task running this code".
//It plays the part of current_task in the custom RTOS. NULL in the main thread.
static __thread TCB_t *self;

char * get_rtos_name(void)
{
	return "pthread";
}

//Makes kernel_lock (error-checking, not recursive) and kernel_cond (timeouts on CLOCK_MONOTONIC)
static void kernel_lock_create(void)
{
	pthread_mutexattr_t mutex_attr;
	pthread_mutexattr_init(&mutex_attr);
	pthread_mutexattr_settype(&mutex_attr, PTHREAD_MUTEX_ERRORCHECK);
	pthread_mutex_init(&kernel_lock, &mutex_attr);

	pthread_condattr_t cond_attr;
	pthread_condattr_init(&cond_attr);
	pthread_condattr_setclock(&cond_attr, CLOCK_MONOTONIC);	//timeouts unaffected by wall clock changes
	pthread_cond_init(&kernel_cond, &cond_attr);
}

//Objects can be created and used from main() before run_scheduler(), so initialise on first use
static void kernel_lock_init(void)
{
	static pthread_once_t once = PTHREAD_ONCE_INIT;
	pthread_once(&once, kernel_lock_create);
}

//Fills in a TCB; the thread itself is started later by run_scheduler()
static void init_task(TCB_t *tcb, void (*task_handler)(void*), const char *name, uint8_t priority)
{
	tcb->k.name = name;
	tcb->k.priority = priority;
	tcb->k.notify_value = 0;
	tcb->k.notify_pending = false;
	tcb->task_handler = task_handler;
}

//stack_size is accepted for API compatibility; threads get the host default (8 MB on Linux)
taskhandle_t create_task(void (*task_handler)(void*), const char *name, uint16_t stack_size, uint8_t priority)
{
	if(!rtos_require_create_allowed("create_task"))
	{
		return NULL;
	}
	if(next_task_index >= MAX_TASKS)
	{
		LOG_ERR("sched", "%s: no free task slot, increase MAX_TASKS", name);
		return NULL;
	}
	if(priority > RTOS_PRIORITY_MAX)
	{
		LOG_WRN("sched", "%s: priority %u above RTOS_PRIORITY_MAX, using %u", name, (unsigned)priority, RTOS_PRIORITY_MAX);
		priority = RTOS_PRIORITY_MAX;
	}
	TCB_t *tcb = &user_tasks[next_task_index++];
	init_task(tcb, task_handler, name, priority);
	return tcb;
}

//Host threads have megabyte stacks that nothing paints, so there is nothing meaningful to report
bool get_task_stack_usage(taskhandle_t task, uint32_t *used, uint32_t *size)
{
	return false;
}

taskhandle_t get_timer_task(void)
{
	return &user_tasks[TIMER_SLOT];
}

//CPU time the host gave a thread, in ns (its per-thread CPU clock); 0 if it can't be read
static uint64_t thread_cpu_ns(pthread_t thread)
{
	clockid_t clock;
	struct timespec used;
	if((pthread_getcpuclockid(thread, &clock) != 0) || (clock_gettime(clock, &used) != 0))
	{
		return 0;
	}
	return (uint64_t)used.tv_sec * 1000000000U + (uint64_t)used.tv_nsec;
}

//Slots from TIMER_SLOT on (no idle task). The TCBs don't change once the threads run, so no lock.
//Only the caller's own state is known: the host decides about the other threads.
uint32_t get_task_list(task_info_t *list, uint32_t max)
{
	uint32_t count = next_task_index - TIMER_SLOT;
	for(uint32_t i = 0; (i < count) && (i < max); i++)
	{
		TCB_t *tcb = &user_tasks[TIMER_SLOT + i];
		list[i].handle = tcb;
		list[i].name = tcb->k.name;
		list[i].priority = tcb->k.priority;
		list[i].state = (tcb == self) ? TASK_STATE_RUNNING : TASK_STATE_UNKNOWN;
		list[i].run_time = thread_cpu_ns(tcb->thread);
	}
	return count;
}

static uint64_t tick_start_ms;

//Wall time in ns since tick 0 (about when the program started): a thread's CPU time over this
//is its share of one host core
uint64_t get_run_time_now(void)
{
	(void)get_rtos_tick_count();	//sets tick_start_ms on the first call
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	return (uint64_t)now.tv_sec * 1000000000U + (uint64_t)now.tv_nsec - tick_start_ms * 1000000U;
}

//Entry point of every thread: records which task this thread is, then runs the task function
static void *thread_function(void *arg)
{
	self = arg;
	//Thread names show up in gdb ("info threads"), top -H and ps -L
	char name[16];	//Linux limit, including the '\0'
	snprintf(name, sizeof(name), "%s", self->k.name);
	pthread_setname_np(pthread_self(), name);
	self->task_handler(NULL);
	return NULL;
}

//Never returns while tasks run: the main thread waits for them
void run_scheduler(void)
{
	kernel_lock_init();
	(void)get_rtos_tick_count();	//tick 0 = now, if no log line has started the clock yet
	rtos_end_init_phase();
	init_task(&user_tasks[TIMER_SLOT], timer_manager, "timer", RTOS_PRIORITY_MAX);

	//create_task() only filled in TCBs; the threads start here, so like on the board nothing
	//runs before run_scheduler()
	for(uint32_t i = TIMER_SLOT; i < next_task_index; i++)
	{
		int result = pthread_create(&user_tasks[i].thread, NULL, thread_function, &user_tasks[i]);
		if (result != 0) {
			LOG_ERR("sched", "%s: thread creation failed: %s", user_tasks[i].k.name, strerror(result));
			exit(1);
		}
	}

	for(uint32_t i = TIMER_SLOT; i < next_task_index; i++)
	{
		pthread_join(user_tasks[i].thread, NULL);
	}
	LOG_INF("sched", "all threads completed");
}

//Host time in ms from CLOCK_MONOTONIC: never jumps when the wall clock is changed
static uint64_t monotonic_ms(void)
{
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	return (uint64_t)now.tv_sec * 1000U + (uint64_t)now.tv_nsec / 1000000U;
}

//tick_start_ms: monotonic_ms() at tick 0, declared above get_run_time_now()
static void set_tick_start(void)
{
	tick_start_ms = monotonic_ms();
}

//Milliseconds since the first call, so ticks start at 0 with the first log line (TICK_HZ = 1000)
uint32_t get_rtos_tick_count(void)
{
	static pthread_once_t once = PTHREAD_ONCE_INIT;
	pthread_once(&once, set_tick_start);
	return (uint32_t)(monotonic_ms() - tick_start_ms);
}

//Critical section = kernel_lock. Not nestable: entering again from the same thread is a bug
//(EDEADLK), so it is reported and stops the program instead of deadlocking
void port_enter_critical(void)
{
	kernel_lock_init();
	int result = pthread_mutex_lock(&kernel_lock);
	if(result != 0)
	{
		LOG_ERR("sched", "critical section: %s", strerror(result));
		cpu_halt();
	}
}

void port_exit_critical(void)
{
	pthread_mutex_unlock(&kernel_lock);
}

//The calling thread's task, NULL in the main thread (before run_scheduler() or in main())
kernel_task_t *port_current_task(void)
{
	return self ? &self->k : NULL;
}

//pthread_cond_(timed)wait unlocks kernel_lock while sleeping and locks it again before returning,
//which is exactly what kernel.h asks of port_wait. object isn't needed: every port_wake() wakes
//all sleepers, and each one re-checks its own condition.
void port_wait(const void *object, uint32_t ticks)
{
	if(ticks == KERNEL_WAIT_FOREVER)
	{
		pthread_cond_wait(&kernel_cond, &kernel_lock);
		return;
	}
	//timedwait wants an absolute time on the condition's clock (CLOCK_MONOTONIC): now + ticks ms
	struct timespec deadline;
	clock_gettime(CLOCK_MONOTONIC, &deadline);
	deadline.tv_sec += ticks / TICK_HZ;
	deadline.tv_nsec += (long)(ticks % TICK_HZ) * (1000000000L / TICK_HZ);
	if(deadline.tv_nsec >= 1000000000L)	//carry into seconds; tv_nsec must stay below 1e9
	{
		deadline.tv_sec++;
		deadline.tv_nsec -= 1000000000L;
	}
	pthread_cond_timedwait(&kernel_cond, &kernel_lock, &deadline);
}

//Wakes every waiting thread, not only those waiting on object: simpler than one condition per
//object, and cheap with a handful of tasks
void port_wake(const void *object)
{
	pthread_cond_broadcast(&kernel_cond);
}
