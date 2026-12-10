/*
 * rtos.h on FreeRTOS: thin wrappers. ms are converted to ticks, RTOS_WAIT_FOREVER to portMAX_DELAY,
 * stack sizes from bytes to StackType_t words, and create failures return NULL like the other backends.
 */

#include "rtos.h"
#include "hal_cpu.h"
#include "FreeRTOS.h"
#include "task.h"
#include "log.h"
#include <limits.h>
#include <stdint.h>
#include <queue.h>
#include "timers.h"
#include "semphr.h"

_Static_assert(configMAX_PRIORITIES == RTOS_PRIORITY_MAX + 1, "FreeRTOSConfig.h priorities out of sync with rtos.h");
_Static_assert(configTIMER_TASK_PRIORITY == RTOS_PRIORITY_MAX, "timer task must run at RTOS_PRIORITY_MAX");

static TickType_t ms_to_ticks(uint32_t ms)
{
	return (ms == RTOS_WAIT_FOREVER) ? portMAX_DELAY : pdMS_TO_TICKS(ms);
}

char * get_rtos_name()
{
	return "FreeRTOS";
}

void run_scheduler()
{
	vTaskStartScheduler();
}

taskhandle_t create_task(void (*task_handler)(void*), const char *name, uint16_t stack_size, uint8_t priority)
{
	TaskHandle_t task_handle = NULL;
	if(priority > RTOS_PRIORITY_MAX)
	{
		LOG_WRN("sched", "%s: priority %u above RTOS_PRIORITY_MAX, using %u", name, (unsigned)priority, RTOS_PRIORITY_MAX);
		priority = RTOS_PRIORITY_MAX;
	}
	if(xTaskCreate(task_handler, name, stack_size / sizeof(StackType_t), NULL, priority, &task_handle) != pdPASS)
	{
		LOG_ERR("sched", "%s: xTaskCreate failed (out of FreeRTOS heap?)", name);
		return NULL;
	}
	return task_handle;
}

const char *get_task_name(taskhandle_t task)
{
	return pcTaskGetName(task);
}

uint32_t get_task_stack_unused(taskhandle_t task)
{
	return (uint32_t)uxTaskGetStackHighWaterMark(task) * sizeof(StackType_t);
}

taskhandle_t get_timer_task(void)
{
	return xTimerGetTimerDaemonTaskHandle();
}

void rtos_delay_tick(uint32_t tick_count)
{
	vTaskDelay(tick_count);
}

void rtos_delay_ms(uint32_t ms)
{
	vTaskDelay(ms_to_ticks(ms));
}

void rtos_delay_until_ms(uint32_t *previous_wake_time,uint32_t ms)
{
	vTaskDelayUntil(previous_wake_time, pdMS_TO_TICKS(ms));
}

uint32_t get_rtos_tick_count()
{
	return xTaskGetTickCount();
}

void notify_task_setbit(taskhandle_t dest_task,uint32_t bit)
{
	xTaskNotify(dest_task, bit, eSetBits);
}

bool notify_task_wait(uint32_t block_time_ms,uint32_t * notification_value)
{
	BaseType_t result = xTaskNotifyWait( pdFALSE,          /* Don't clear bits on entry. */
	                                     ULONG_MAX,        /* Clear all bits on exit. */
	                                     notification_value, /* Stores the notified value. */
	                                     ms_to_ticks(block_time_ms) );
	return (result == pdPASS);
}

queuehandle_t create_queue(const uint32_t queue_length,const uint32_t item_size)
{
	QueueHandle_t q_handle = xQueueCreate(queue_length,item_size);
	if(q_handle == NULL)
	{
		LOG_ERR("queue", "create: out of FreeRTOS heap");
	}
	return q_handle;
}

bool send_to_queue(queuehandle_t handle,void * data, uint32_t ms)
{
	return (xQueueSend(handle, data, ms_to_ticks(ms)) == pdPASS);
}

bool receive_from_queue(queuehandle_t handle,void * data, uint32_t ms)
{
	return (xQueueReceive(handle, data, ms_to_ticks(ms)) == pdPASS);
}

timerhandle_t create_and_start_software_timer(uint32_t ms,bool auto_reload,void callback( timerhandle_t timer_handle ))
{
	TimerHandle_t soft_timer = xTimerCreate("", pdMS_TO_TICKS(ms), auto_reload, NULL, (TimerCallbackFunction_t)callback);
	if(soft_timer == NULL)
	{
		LOG_ERR("swtmr", "create: out of FreeRTOS heap");
		return NULL;
	}
	if(xTimerStart(soft_timer, 0) != pdPASS)
	{
		LOG_ERR("swtmr", "failed to start timer (timer command queue full)");
	}
	return soft_timer;
}

semaphore_handle_t create_binary_semaphore()
{
	return xSemaphoreCreateBinary();
}

semaphore_handle_t create_counting_semaphore(uint32_t max_count,uint32_t initial_count)
{
	return xSemaphoreCreateCounting(max_count, initial_count);
}

bool take_semaphore(semaphore_handle_t handle,uint32_t ms)
{
	return (xSemaphoreTake(handle, ms_to_ticks(ms)) == pdTRUE);
}

bool give_semaphore(semaphore_handle_t handle)
{
	return (xSemaphoreGive(handle) == pdTRUE);
}

mutex_handle_t create_mutex(void)
{
	return xSemaphoreCreateMutex();
}

bool take_mutex(mutex_handle_t handle, uint32_t ms)
{
	return (xSemaphoreTake(handle, ms_to_ticks(ms)) == pdTRUE);
}

bool give_mutex(mutex_handle_t handle)
{
	return (xSemaphoreGive(handle) == pdTRUE);
}
