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
 * Everything here is for tasks only, not interrupt handlers.
 * The target picks the backend (SConstruct: h7-rtos, h7-free, pc); the application never does.
 *
 * Docs: src/README.md "Folders" and "3. What the tasks do"; docs/notes/custom_rtos.md;
 *       docs/rtos/FreeRTOS/FreeRTOS.txt for the FreeRTOS calls these map to.
 */

#include <stdint.h>
#include <stdbool.h>

typedef void * taskhandle_t;
typedef void * queuehandle_t;
typedef void * timerhandle_t;
typedef void * semaphore_handle_t;
typedef void * mutex_handle_t;

#define RTOS_WAIT_FOREVER	UINT32_MAX

//Higher number = higher priority. 0 is the idle task; the timer manager runs at RTOS_PRIORITY_MAX,
//so application tasks use 1 .. RTOS_PRIORITY_MAX - 1.
//The custom RTOS and FreeRTOS run the highest priority ready task and round robin among equals.
//pthread ignores priorities (the host OS schedules the threads).
#define RTOS_PRIORITY_IDLE	0U
#define RTOS_PRIORITY_MAX	7U

char * get_rtos_name();
//stack_size in bytes (multiple of 8). name is kept by pointer: pass a string literal.
taskhandle_t create_task(void (*task_handler)(void*), const char *name, uint16_t stack_size, uint8_t priority);
const char *get_task_name(taskhandle_t task);
//How much of its stack a task has needed so far: *used = the deepest it has ever been (bytes,
//the "high-water mark"), *size = the stack size it was given. A task whose used gets close to size
//is about to overflow into whatever lies below its stack.
//Returns false when the backend can't measure it (pthread: threads get large host stacks).
bool get_task_stack_usage(taskhandle_t task, uint32_t *used, uint32_t *size);
//The software timer manager task, for stack reports (NULL if the backend has no such task)
taskhandle_t get_timer_task(void);
void run_scheduler();

void rtos_delay_tick(uint32_t tick_count);
void rtos_delay_ms(uint32_t ms);
//Periodic delay: wakes at *previous_wake_time + ms and stores that in *previous_wake_time
void rtos_delay_until_ms(uint32_t *previous_wake_time,uint32_t ms);
uint32_t get_rtos_tick_count();

//Direct-to-task notifications: bits OR'ed into a per task value; wait returns and clears them
void notify_task_setbit(taskhandle_t dest_task,uint32_t bit);
bool notify_task_wait(uint32_t block_time_ms,uint32_t * notification_value);

queuehandle_t create_queue(const uint32_t queue_length,const uint32_t item_size);
bool send_to_queue(queuehandle_t handle,void * data, uint32_t ms);
bool receive_from_queue(queuehandle_t handle,void * data, uint32_t ms);

//Callbacks run in the timer manager task: they may use this API but should not block for long
timerhandle_t create_and_start_software_timer(uint32_t ms,bool auto_reload,void callback( timerhandle_t timer_handle ));

semaphore_handle_t create_binary_semaphore();
semaphore_handle_t create_counting_semaphore(uint32_t max_count,uint32_t initial_count);
bool take_semaphore(semaphore_handle_t handle,uint32_t ms);
//Doesn't wait: false when the count is already at its maximum
bool give_semaphore(semaphore_handle_t handle);

//Mutex: only the task that took it may give it back. Not recursive. FreeRTOS adds priority
//inheritance; the custom RTOS and pthread don't, so keep the held sections short.
mutex_handle_t create_mutex(void);
bool take_mutex(mutex_handle_t handle, uint32_t ms);
bool give_mutex(mutex_handle_t handle);

#endif /* RTOS_H_ */
