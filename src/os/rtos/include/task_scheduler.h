#ifndef TASK_SCHEDULER_H_
#define TASK_SCHEDULER_H_

/*
 * Custom RTOS internals: the TCB (task control block), task slots and stack layout. Private to
 * src/os/rtos; the application only sees rtos.h.
 *
 * Docs: src/os/rtos/scheduler.md "Tasks and TCBs", "Stacks".
 */

#include "kernel.h"
#include "timeout_list.h"

/*
 * Stacks live in DTCM (128 KB at 0x20000000: single-cycle, no cache), carved downwards from the top.
 * Each one grows down from its *_START address towards the next one:
 *
 *   0x20020000  SCHED_STACK_START  MSP: handlers (SysTick, PendSV, faults) after run_scheduler()
 *   0x2001F800  IDLE_STACK_START   slot 0
 *   0x2001F000  TIMER_STACK_START  slot 1, timer manager
 *   0x2001E800  FIRST_STACK_START  first create_task(); each next task starts where the last ended
 *
 * The MSP region is a SIZE_TASK_STACK slot like the others. Before run_scheduler(), main() runs on
 * the initial MSP in AXI SRAM (vectors[0]).
 */
//Idle and timer manager stacks. The timer manager runs the timer callbacks, which log:
//one log_write needs ~0.5-1 KB (line buffer, vsnprintf, _write) plus the exception frames.
#define SIZE_TASK_STACK		3072U	//idle + timer (timer logs); 2048 left timer ~77% used
//Smallest stack create_task() accepts: the initial frame (17 words + the FP frame when the task
//uses the FPU) plus room for a few calls
#define MIN_TASK_STACK		256U

//DTCM RAM (RM0433 memory map), where all task stacks are carved from
#define SRAM_START			0x20000000U
#define SIZE_SRAM			( (128) * (1024))
#define SRAM_END			( (SRAM_START) + (SIZE_SRAM))

//Initial top of each stack (it grows down from here), see the table above
#define SCHED_STACK_START	SRAM_END
#define IDLE_STACK_START	( (SRAM_END) - (1 * SIZE_TASK_STACK) )
#define TIMER_STACK_START	( (SRAM_END) - (2 * SIZE_TASK_STACK) )
#define FIRST_STACK_START	( (SRAM_END) - (3 * SIZE_TASK_STACK) )

//READY = may be picked by update_next_task (includes the running task); BLOCKED = in port_wait
#define TASK_READY_STATE 	0x00
#define TASK_BLOCKED_STATE 	0xFF

typedef struct
{
	kernel_task_t k;			//first member: a taskhandle_t points here
	uint32_t psp_value;			//saved stack pointer while the task isn't running (see PendSV_Handler)
	uint8_t current_state;		//TASK_READY_STATE or TASK_BLOCKED_STATE
	const void *wait_object;	//what port_wait() waits on, NULL for a plain delay
	timeout_node_t timeout;		//on the timeout list while blocked with a time limit
	void (*task_handler)(void* parameters);	//the task function given to create_task()
	uint32_t *stack_limit;		//lowest address of the stack, holds the overflow canary
	uint32_t stack_size;		//bytes
	uint64_t run_time;			//CPU cycles spent running, added up at each switch-out (cpu_cycles)
}TCB_t;

#define MAX_TASKS           8	//idle + timer + 6 tasks

#endif /* TASK_SCHEDULER_H_ */
