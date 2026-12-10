
#ifndef TASK_SCHEDULER_H_
#define TASK_SCHEDULER_H_

/* Stack memory calculations */
//Idle and timer manager stacks. The timer manager runs the timer callbacks, which log:
//one log_write needs ~0.5-1 KB (line buffer, vsnprintf, _write) plus the exception frames.
#define SIZE_TASK_STACK		2048U
#define SIZE_SCHED_STACK	1024U

#define SRAM_START			0x20000000U
#define SIZE_SRAM			( (128) * (1024))
#define SRAM_END			( (SRAM_START) + (SIZE_SRAM))

#define SCHED_STACK_START	SRAM_END
#define IDLE_STACK_START	( (SRAM_END) - (1 * SIZE_TASK_STACK) )
#define TIMER_STACK_START	( (SRAM_END) - (2 * SIZE_TASK_STACK) )
#define FIRST_STACK_START	( (SRAM_END) - (3 * SIZE_TASK_STACK) )

#define TASK_READY_STATE 	0x00
#define TASK_BLOCKED_STATE 	0xFF

#define TICK_HZ				1000U


typedef struct
{
	uint32_t psp_value;
	uint32_t block_count;
	uint8_t current_state;
	uint32_t notification_value;
    uint8_t notification_status;
    uint8_t queue_waiting_state;
    uint32_t currently_waiting_queue;
	void (*task_handler)(void* parameters);
	uint32_t *stack_limit;	//lowest address of the stack, holds the overflow canary
}TCB_t;


TCB_t * get_current_task_tcb();
void schedule(void);
void rtos_delay_until_absolute(uint32_t absolute_time);

#define MAX_TASKS           5

extern uint32_t tick_in_hz;

#endif /* TASK_SCHEDULER_H_ */
