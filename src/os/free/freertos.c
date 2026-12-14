/*
 * rtos.h on FreeRTOS: thin wrappers. ms are converted to ticks, RTOS_WAIT_FOREVER to portMAX_DELAY,
 * stack sizes from bytes to StackType_t words, and create failures return NULL like the other backends.
 * Target h7-free. The kernel itself (tasks.c, queue.c, timers.c, port.c...) is upstream FreeRTOS,
 * unchanged; its settings are in FreeRTOSConfig.h and its hooks in freertos_hook.c.
 *
 * Docs: docs/reference/freertos/FreeRTOS.txt; README.md in this folder (upstream);
 *       https://www.freertos.org/a00106.html (API reference).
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

//rtos.h timeout in ms to FreeRTOS ticks; RTOS_WAIT_FOREVER becomes portMAX_DELAY (block with no timeout)
static TickType_t ms_to_ticks(uint32_t ms)
{
	return (ms == RTOS_WAIT_FOREVER) ? portMAX_DELAY : pdMS_TO_TICKS(ms);
}

char * get_rtos_name(void)
{
	return "FreeRTOS";
}

//Creates the idle and timer daemon tasks, starts SysTick and starts the highest priority task.
//Only returns if the FreeRTOS heap is too small for the idle or timer task.
void run_scheduler(void)
{
	rtos_end_init_phase();
	vTaskStartScheduler();
}

//FreeRTOS can tell how much stack was never used, but not how big the stack is, so the sizes
//given to create_task() are remembered here (the timer task's size comes from FreeRTOSConfig.h).
//Tasks created after the table is full still run; get_task_stack_usage() just returns false for them.
#define MAX_TRACKED_TASKS	8
static struct
{
	TaskHandle_t handle;
	uint32_t stack_bytes;
} task_stacks[MAX_TRACKED_TASKS];

taskhandle_t create_task(void (*task_handler)(void*), const char *name, uint16_t stack_size, uint8_t priority)
{
	TaskHandle_t task_handle = NULL;
	if(!rtos_require_create_allowed("create_task"))
	{
		return NULL;
	}
	if(priority > RTOS_PRIORITY_MAX)
	{
		LOG_WRN("sched", "%s: priority %u above RTOS_PRIORITY_MAX, using %u", name, (unsigned)priority, RTOS_PRIORITY_MAX);
		priority = RTOS_PRIORITY_MAX;
	}
	//xTaskCreate wants the depth in StackType_t words (4 bytes on Cortex-M), rtos.h uses bytes
	if(xTaskCreate(task_handler, name, stack_size / sizeof(StackType_t), NULL, priority, &task_handle) != pdPASS)
	{
		LOG_ERR("sched", "%s: xTaskCreate failed (out of FreeRTOS heap?)", name);
		return NULL;
	}
	for(int i = 0; i < MAX_TRACKED_TASKS; i++)
	{
		if(task_stacks[i].handle == NULL)
		{
			task_stacks[i].handle = task_handle;
			task_stacks[i].stack_bytes = stack_size;
			break;
		}
	}
	return task_handle;
}

const char *get_task_name(taskhandle_t task)
{
	return pcTaskGetName(task);
}

//Stack size in bytes that task was created with, 0 if it isn't known (idle task, untracked task)
static uint32_t stack_bytes_of(TaskHandle_t task)
{
	if(task == xTimerGetTimerDaemonTaskHandle())
	{
		return configTIMER_TASK_STACK_DEPTH * sizeof(StackType_t);
	}
	for(int i = 0; i < MAX_TRACKED_TASKS; i++)
	{
		if(task_stacks[i].handle == task)
		{
			return task_stacks[i].stack_bytes;
		}
	}
	return 0;
}

//uxTaskGetStackHighWaterMark: the fewest words that were ever free, found the same way as in the
//custom RTOS (FreeRTOS fills new stacks with 0xA5 and counts the untouched words)
bool get_task_stack_usage(taskhandle_t task, uint32_t *used, uint32_t *size)
{
	uint32_t stack_bytes = stack_bytes_of(task);
	if(stack_bytes == 0)
	{
		return false;
	}
	uint32_t never_used = (uint32_t)uxTaskGetStackHighWaterMark(task) * sizeof(StackType_t);
	*size = stack_bytes;
	*used = stack_bytes - never_used;
	return true;
}

taskhandle_t get_timer_task(void)
{
	return xTimerGetTimerDaemonTaskHandle();
}

//uxTaskGetSystemState (configUSE_TRACE_FACILITY) fills one TaskStatus_t per task with the scheduler
//suspended, so the states are a consistent snapshot. It refuses (returns 0) when the array is too
//small, hence room for a few more than MAX_TRACKED_TASKS (idle and timer come on top). Its order
//follows the ready and blocked lists; xTaskNumber is the creation order, so sort by that.
#define MAX_LISTED_TASKS	(MAX_TRACKED_TASKS + 4)
uint32_t get_task_list(task_info_t *list, uint32_t max)
{
	TaskStatus_t status[MAX_LISTED_TASKS];
	UBaseType_t count = uxTaskGetSystemState(status, MAX_LISTED_TASKS, NULL);
	for(UBaseType_t i = 1; i < count; i++)
	{
		TaskStatus_t moving = status[i];
		UBaseType_t j = i;
		for( ; (j > 0) && (status[j - 1].xTaskNumber > moving.xTaskNumber); j--)
		{
			status[j] = status[j - 1];
		}
		status[j] = moving;
	}
	for(UBaseType_t i = 0; (i < count) && (i < max); i++)
	{
		list[i].handle = status[i].xHandle;
		list[i].name = status[i].pcTaskName;
		list[i].priority = (uint8_t)status[i].uxCurrentPriority;
		list[i].run_time = status[i].ulRunTimeCounter;	//the running task's current slice not yet in it
		switch(status[i].eCurrentState)
		{
			case eRunning:   list[i].state = TASK_STATE_RUNNING; break;
			case eReady:     list[i].state = TASK_STATE_READY; break;
			case eBlocked:   list[i].state = TASK_STATE_BLOCKED; break;
			case eSuspended: list[i].state = TASK_STATE_SUSPENDED; break;
			default:         list[i].state = TASK_STATE_UNKNOWN; break;
		}
	}
	return (uint32_t)count;
}

uint64_t get_run_time_now(void)
{
	return portGET_RUN_TIME_COUNTER_VALUE();
}

void rtos_delay_tick(uint32_t tick_count)
{
	vTaskDelay(tick_count);
}

void rtos_delay_ms(uint32_t ms)
{
	vTaskDelay(ms_to_ticks(ms));
}

//A period, not a timeout, so plain pdMS_TO_TICKS: RTOS_WAIT_FOREVER has no meaning here
void rtos_delay_until_ms(uint32_t *previous_wake_time,uint32_t ms)
{
	vTaskDelayUntil(previous_wake_time, pdMS_TO_TICKS(ms));
}

uint32_t get_rtos_tick_count(void)
{
	return xTaskGetTickCount();
}

//eSetBits: OR bit into the task's notification value, like the kernel version in notification.c
void notify_task_setbit(taskhandle_t dest_task,uint32_t bit)
{
	xTaskNotify(dest_task, bit, eSetBits);
}

//portYIELD_FROM_ISR pends PendSV when the woken task outranks the interrupted one, so it runs
//as soon as the handler returns instead of at the next tick
void notify_task_setbit_from_isr(taskhandle_t dest_task,uint32_t bit)
{
	BaseType_t higher_priority_woken = pdFALSE;
	xTaskNotifyFromISR(dest_task, bit, eSetBits, &higher_priority_woken);
	portYIELD_FROM_ISR(higher_priority_woken);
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
	if(!rtos_require_create_allowed("create_queue"))
	{
		return NULL;
	}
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

//xTimerStart doesn't start the timer itself: it posts a command to the timer daemon task's queue,
//and the daemon starts the timer when it runs (after run_scheduler(), for timers made in main())
timerhandle_t create_and_start_software_timer(uint32_t ms,bool auto_reload,void callback( timerhandle_t timer_handle ))
{
	if(!rtos_require_create_allowed("create_and_start_software_timer"))
	{
		return NULL;
	}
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

semaphore_handle_t create_binary_semaphore(void)
{
	if(!rtos_require_create_allowed("create_binary_semaphore"))
	{
		return NULL;
	}
	return xSemaphoreCreateBinary();
}

semaphore_handle_t create_counting_semaphore(uint32_t max_count,uint32_t initial_count)
{
	if(!rtos_require_create_allowed("create_counting_semaphore"))
	{
		return NULL;
	}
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

//Unlike src/os/kernel/mutex.c, a FreeRTOS mutex has priority inheritance: while a higher priority
//task waits for it, the owner runs at that higher priority
mutex_handle_t create_mutex(void)
{
	if(!rtos_require_create_allowed("create_mutex"))
	{
		return NULL;
	}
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
