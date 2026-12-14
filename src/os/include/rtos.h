#ifndef RTOS_H_
#define RTOS_H_

/*
 * The RTOS API used by the application, the same on every backend:
 *   src/os/rtos    custom RTOS (Cortex-M7)   } scheduling in the backend, objects in src/os/kernel
 *   src/os/pthread pthreads (PC)             }
 *   src/os/free    FreeRTOS wrappers
 *
 * Times are in ms. Waits take RTOS_WAIT_FOREVER for no timeout; 0 means don't wait.
 * Create functions return NULL when out of memory or objects (and log an error).
 * Everything here is for tasks only, not interrupt handlers, except notify_task_setbit_from_isr().
 * The target picks the backend (SConstruct: h7-rtos, h7-free, pc); the application never does.
 *
 * Docs: src/walkthrough.md "Folders" and "3. What the tasks do"; src/os/rtos/scheduler.md;
 *       docs/reference/freertos/FreeRTOS.txt for the FreeRTOS calls these map to.
 */

#include <stdint.h>
#include <stdbool.h>

//Opaque handles: what they point to depends on the backend (a TCB, a queue_t, a FreeRTOS handle)
typedef void * taskhandle_t;
typedef void * queuehandle_t;
typedef void * timerhandle_t;
typedef void * semaphore_handle_t;
typedef void * mutex_handle_t;

//Timeout value for "wait as long as it takes"
#define RTOS_WAIT_FOREVER	UINT32_MAX

//Higher number = higher priority. 0 is the idle task; the timer manager runs at RTOS_PRIORITY_MAX,
//so application tasks use 1 .. RTOS_PRIORITY_MAX - 1.
//The custom RTOS and FreeRTOS run the highest priority ready task and round robin among equals.
//pthread ignores priorities (the host OS schedules the threads).
#define RTOS_PRIORITY_IDLE	0U
#define RTOS_PRIORITY_MAX	7U

/* ---- Tasks and scheduler ---- */

//"CustomRTOS", "FreeRTOS" or "pthread", for the boot banner
char * get_rtos_name(void);
//Creates a task that runs task_handler(NULL) once the scheduler starts; the function must never
//return. stack_size in bytes (multiple of 8, at least 256 on the custom RTOS). priority
//1 .. RTOS_PRIORITY_MAX - 1 (higher values are clamped with a warning). name is kept by
//pointer: pass a string literal. Returns NULL (and logs why) when out of slots or memory.
//Call before run_scheduler(): the pthread backend starts its threads only there.
taskhandle_t create_task(void (*task_handler)(void*), const char *name, uint16_t stack_size, uint8_t priority);
//The name given to create_task() ("timer" for the timer manager task)
const char *get_task_name(taskhandle_t task);
//How much of its stack a task has needed so far: *used = the deepest it has ever been (bytes,
//the "high-water mark"), *size = the stack size it was given. A task whose used gets close to size
//is about to overflow into whatever lies below its stack.
//Returns false when the backend can't measure it (pthread: threads get large host stacks).
bool get_task_stack_usage(taskhandle_t task, uint32_t *used, uint32_t *size);
//The software timer manager task, for stack reports (NULL if the backend has no such task)
taskhandle_t get_timer_task(void);

//What a task is doing at the moment get_task_list() looks
typedef enum
{
	TASK_STATE_RUNNING,		//the caller of get_task_list() (one core: the only one running)
	TASK_STATE_READY,		//could run, waits for the CPU
	TASK_STATE_BLOCKED,		//waits for a queue, semaphore, mutex, notification or delay
	TASK_STATE_SUSPENDED,	//FreeRTOS only: also a task blocked with no time limit
	TASK_STATE_UNKNOWN,		//pthread: the host OS schedules the threads and doesn't tell
} task_state_t;

typedef struct
{
	taskhandle_t handle;	//for get_task_name(), get_task_stack_usage()
	const char *name;
	uint8_t priority;
	task_state_t state;
	uint64_t run_time;		//time spent running so far, in get_run_time_now() units
} task_info_t;

//Every task, the idle and timer tasks included (pthread has no idle task), in the order they were
//created. Fills at most max entries and returns how many tasks there are, which may be more.
//Call from a task, once the scheduler runs.
uint32_t get_task_list(task_info_t *list, uint32_t max);
//Clock for task_info_t.run_time: CPU use of a task = its run_time growth / this clock's growth.
//Board: CPU cycles (interrupt time counts for the task they interrupted). PC: ns of host time,
//run_time being the thread's CPU time. 0 if the backend can't measure it.
uint64_t get_run_time_now(void);
//Starts the tasks (and the timer manager task). Never returns on the board; on the PC it returns
//only when every thread has ended, which the demo's tasks never do.
//Ends the init phase (rtos_end_init_phase): create_* must not be used afterwards.
void run_scheduler(void);

//Init-phase gate (docs/guides/coding_standard.md): create_* / heap for RTOS objects only before
//run_scheduler(). Backends call rtos_end_init_phase() when the scheduler starts.
void rtos_end_init_phase(void);
bool rtos_create_allowed(void);
//false (and logs) when create is attempted after the init phase
bool rtos_require_create_allowed(const char *what);

/* ---- Time ---- */

//Sleep: the calling task blocks and other tasks run (busy_delay_ms in hal_cpu.h spins instead)
void rtos_delay_tick(uint32_t tick_count);
void rtos_delay_ms(uint32_t ms);
//Periodic delay: wakes at *previous_wake_time + ms and stores that in *previous_wake_time.
//Start with *previous_wake_time = get_rtos_tick_count(); the period doesn't drift.
void rtos_delay_until_ms(uint32_t *previous_wake_time,uint32_t ms);
//Ticks (= ms) since the scheduler started (PC: since the first call). Wraps after 49.7 days:
//compare times as differences (now - start), never as now > deadline.
uint32_t get_rtos_tick_count(void);

/* ---- Direct-to-task notifications ---- */

//Bits are OR'ed into a per task value: several notifications before the task reads them add up
//ORs bit into dest_task's value and wakes it if it waits in notify_task_wait()
void notify_task_setbit(taskhandle_t dest_task,uint32_t bit);
//The same from an interrupt handler (the only call here that handlers may make): the woken task
//runs once the handler returns, if it outranks the interrupted one. FreeRTOS: the handler's NVIC
//priority must be 5..15 (configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY and below in urgency).
//pthread: callable from any thread, which is what stands in for an interrupt on the PC.
void notify_task_setbit_from_isr(taskhandle_t dest_task,uint32_t bit);
//Waits up to block_time_ms for a notification to the calling task, then stores the accumulated
//bits in *notification_value and clears them. false on timeout (ignore *notification_value then).
bool notify_task_wait(uint32_t block_time_ms,uint32_t * notification_value);

/* ---- Queues: fixed-size items, copied in and out, first in first out ---- */

//queue_length items of item_size bytes each. NULL when out of heap or a size is 0.
queuehandle_t create_queue(const uint32_t queue_length,const uint32_t item_size);
//Copies item_size bytes from data into the queue. Waits up to ms while it is full; false on timeout.
bool send_to_queue(queuehandle_t handle,void * data, uint32_t ms);
//Copies the oldest item into data (item_size bytes). Waits up to ms while it is empty; false on timeout.
bool receive_from_queue(queuehandle_t handle,void * data, uint32_t ms);

/* ---- Software timers ---- */

//Calls callback every ms (auto_reload) or once, counted from now. Callbacks run in the timer
//manager task: they may use this API but should not block for long, since every other timer waits.
//NULL when out of timers (MAX_TIMERS in software_timer.c) or memory.
timerhandle_t create_and_start_software_timer(uint32_t ms,bool auto_reload,void callback( timerhandle_t timer_handle ));

/* ---- Semaphores ---- */

//Count 0..1, starts at 0 (empty): the first take waits for a give
semaphore_handle_t create_binary_semaphore(void);
//Count 0..max_count, starts at initial_count. NULL on bad counts or out of memory.
semaphore_handle_t create_counting_semaphore(uint32_t max_count,uint32_t initial_count);
//Decrements the count; waits up to ms while it is 0. false on timeout.
bool take_semaphore(semaphore_handle_t handle,uint32_t ms);
//Increments the count and wakes a waiter. Doesn't wait: false when the count is already at its maximum
bool give_semaphore(semaphore_handle_t handle);

/* ---- Mutexes ---- */

//Only the task that took it may give it back. Not recursive: taking it again from the owner fails
//(custom RTOS and pthread: false at once, with an error line; FreeRTOS: waits out the timeout).
//FreeRTOS adds priority inheritance; the custom RTOS and pthread don't, so keep the held sections short.
//Starts free. NULL when out of memory.
mutex_handle_t create_mutex(void);
//Waits up to ms while another task owns it, then the caller owns it. false on timeout.
bool take_mutex(mutex_handle_t handle, uint32_t ms);
//false if the caller isn't the owner (nothing changes)
bool give_mutex(mutex_handle_t handle);

#endif /* RTOS_H_ */
