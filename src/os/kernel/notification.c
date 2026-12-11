/*
 * Direct-to-task notifications: a 32-bit value per task that other tasks OR bits into.
 * notify_task_wait() waits until a notification is present or the timeout passes, then returns
 * and clears the accumulated bits. Modelled on FreeRTOS xTaskNotify / xTaskNotifyWait.
 * The waiting task waits on its own kernel_task_t, so only a notification (or the timeout) wakes it.
 * API: rtos.h. Used by main.c: the rx and blink tasks report events to notification_task, and the
 * console UART's receive callback wakes the console task (notify_task_setbit_from_isr).
 *
 * Docs: queue.c (the wait loop); kernel.h (kernel_task_t holds notify_value).
 */

#include "kernel.h"

void notify_task_setbit(taskhandle_t dest_task,uint32_t bit)
{
	kernel_task_t *task = kernel_task(dest_task);
	if(task == NULL)
	{
		kernel_fatal("notify_task_setbit: NULL task");
	}
	port_enter_critical();
	task->notify_value |= bit;	//bits from several notifications add up until the task reads them
	task->notify_pending = true;	//separate flag, so a notification with bit 0 still counts
	port_wake(task);	//the task waits on its own kernel_task_t (see notify_task_wait)
	port_exit_critical();
}

//The critical section is PRIMASK on the custom RTOS, which a handler may set and clear as well
//(it runs with PRIMASK clear, or it couldn't have been entered), and port_wake only pends PendSV,
//so the switch to a woken task happens after the handler. On pthread it is a mutex, fine from any
//thread. So the task version serves handlers too.
void notify_task_setbit_from_isr(taskhandle_t dest_task,uint32_t bit)
{
	notify_task_setbit(dest_task, bit);
}

bool notify_task_wait(uint32_t block_time_ms,uint32_t * notification_value)
{
	kernel_task_t *self = port_current_task();
	if(self == NULL || notification_value == NULL)
	{
		kernel_fatal("notify_task_wait: not called from a task, or NULL value pointer");
	}
	kernel_timeout_t timeout;
	kernel_timeout_start(&timeout, get_rtos_tick_count(), kernel_ms_to_ticks(block_time_ms));

	port_enter_critical();
	while(!self->notify_pending)
	{
		if(!kernel_wait(self, &timeout))
		{
			port_exit_critical();
			return false;
		}
	}
	//Read and clear in one critical section, so a bit set in between can't be lost
	*notification_value = self->notify_value;
	self->notify_value = 0;
	self->notify_pending = false;
	port_exit_critical();
	return true;
}
