#ifndef RTOS_H_
#define RTOS_H_

#include <stdint.h>
#include <stdbool.h>

typedef void * taskhandle_t;
typedef void * queuehandle_t;
typedef void * timerhandle_t;
typedef void * semaphore_handle_t;

char * get_rtos_name();
//stack_size in bytes on every backend (multiple of 8)
taskhandle_t create_task(void (*task_handler)(void*),uint16_t stack_size, uint8_t priority);
void run_scheduler();
void rtos_delay_tick(uint32_t tick_count);
void rtos_delay_ms(uint32_t ms);
void rtos_delay_until_ms(uint32_t *previous_wake_time,uint32_t ms);
uint32_t get_rtos_tick_count();
void notify_task_setbit(taskhandle_t dest_task,uint32_t bit);
bool notify_task_wait(uint32_t block_time_ms,uint32_t * notification_value);
queuehandle_t create_queue(const uint32_t queue_length,const uint32_t item_size);
bool send_to_queue(queuehandle_t handle,void * data, uint32_t ms);
bool receive_from_queue(queuehandle_t handle,void * data, uint32_t ms);
timerhandle_t create_and_start_software_timer(uint32_t ms,bool auto_reload,void callback( timerhandle_t timer_handle ));
semaphore_handle_t create_binary_semaphore();
semaphore_handle_t create_counting_semaphore(uint32_t max_count,uint32_t initial_count);
bool take_semaphore(semaphore_handle_t handle,uint32_t ms);
bool give_semaphore(semaphore_handle_t handle);

#endif /* RTOS_H_ */
