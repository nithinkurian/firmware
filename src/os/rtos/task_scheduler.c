/*
 * Custom RTOS scheduler: round robin, 1 ms tick, preemptive.
 *
 * - SysTick_Handler: counts ticks, wakes blocked tasks, pends PendSV.
 * - Blocking calls (delay, queue, notification) mark the task blocked and pend PendSV.
 * - PendSV_Handler: saves the running task's registers on its own stack (PSP),
 *   picks the next ready task, restores its registers and returns into it.
 *
 * Tasks run in Thread mode on PSP; handlers and the scheduler use MSP.
 * See docs/notes/custom_rtos.md.
 */

#include "rtos.h"
#include "hal_cpu.h"
#include <stddef.h>
#include <inttypes.h>
#include "log.h"
#include "task_scheduler.h"
#include "notification.h"
#include "queue.h"
#include "software_timer.h"



static void idle_task(void* parameters); //Idle task


__attribute__((naked)) void init_scheduler_stack(uint32_t sched_top_of_stack);
void init_tasks_stack(void);
void switch_sp_to_psp(void);
__attribute__((naked)) void switch_sp_to_psp(void);
void pend_pendsv();
uint32_t task_stack_init(uint32_t psp_value, void (*task_handler)(void* parameters));
void update_global_tick_count(void);
uint32_t get_tick_count(void);
void init_idle_task_stack(void);
void init_timer_manager_stack(void);
void unblock_tasks(void);


//Fixed slots: 0 = idle task, 1 = software timer manager, 2.. = tasks from create_task()
TCB_t user_tasks[MAX_TASKS];
uint32_t g_tick_count = 0;
//Index of the running task. Starts at 1: run_scheduler() runs the timer manager first.
uint32_t current_task = 1;
//Top of stack for the next create_task(); stacks are carved downwards from FIRST_STACK_START.
//Must stay 8-byte aligned (AAPCS), so stack sizes should be multiples of 8.
uint32_t next_task_start = FIRST_STACK_START;
uint8_t idle_task_index = 0;
uint8_t timer_manager_index = 1;
uint8_t next_task_index = 2;
uint32_t tick_in_hz = 0;

//The lowest words of every task stack hold a known pattern. A task that runs past the end of
//its stack overwrites them (and then the next task's saved context, which shows up later as a
//random fault). Checking on every switch-out catches it close to the cause. Several words, because
//a large local buffer can skip over a single one.
#define STACK_CANARY		0xDEADBEEFU
#define STACK_CANARY_WORDS	8

static void set_stack_canary(TCB_t *tcb, uint32_t stack_top, uint32_t stack_size)
{
	tcb->stack_limit = (uint32_t *)(stack_top - stack_size);
	for(int i = 0; i < STACK_CANARY_WORDS; i++)
	{
		tcb->stack_limit[i] = STACK_CANARY;
	}
}

static bool stack_canary_intact(const TCB_t *tcb)
{
	for(int i = 0; i < STACK_CANARY_WORDS; i++)
	{
		if(tcb->stack_limit[i] != STACK_CANARY)
		{
			return false;
		}
	}
	return true;
}


void idle_task(void* parameters)
{
	while(1);
}

char * get_rtos_name()
{
	return "CustomRTOS";
}

//Never returns. Called from main() on MSP (initial stack from the vector table).
void run_scheduler()
{
	tick_in_hz = TICK_HZ;
	init_scheduler_exception_priorities();

	//Build the fake initial frames for the two built-in tasks
	init_idle_task_stack();
	init_timer_manager_stack();

	//Handlers get their own stack at the top of DTCM. run_scheduler keeps running after this:
	//it has no locals and never returns, so the frame it left on the old stack is not used again.
	init_scheduler_stack(SCHED_STACK_START);

	//Thread mode now uses PSP = slot 1's stack, so the code below already runs "as" slot 1
	switch_sp_to_psp();
	if(user_tasks[1].task_handler == NULL)
	{
		LOG_ERR("sched", "no task created before run_scheduler");
		while(1);
	}

	//Start the tick last: a PendSV before the switch to PSP would save context to PSP = 0
	init_systick_timer(TICK_HZ);

	//Slot 1 (timer manager) is started by a plain call, not by an exception return,
	//so the fake frame built for it is never popped. Every other task starts through PendSV.
	user_tasks[1].task_handler(NULL);
}

//stack_size is in bytes, a multiple of 8. priority is ignored: round robin only.
//The handle returned is the TCB pointer.
taskhandle_t create_task(void (*task_handler)(void*),uint16_t stack_size, uint8_t priority)
{
	//disable interrupt
	disable_interrupt();
	if(next_task_index >= MAX_TASKS)
	{
		LOG_ERR("sched", "no free task control block, increase MAX_TASKS");
		while(1);
	}
	TCB_t * next_task = &user_tasks[next_task_index];
	next_task->task_handler = task_handler;
	next_task->psp_value = next_task_start;
	next_task->current_state = TASK_READY_STATE;
	next_task->psp_value=task_stack_init(next_task->psp_value,next_task->task_handler);
	set_stack_canary(next_task, next_task_start, stack_size);

	next_task_start -= stack_size;
	next_task_index++;

	//enable interrupt
	enable_interrupt();
	return next_task;
}

void init_idle_task_stack(void)
{
	//disable interrupt
	disable_interrupt();
	user_tasks[idle_task_index].psp_value = IDLE_STACK_START;
	user_tasks[idle_task_index].task_handler = idle_task;
	user_tasks[idle_task_index].current_state = TASK_READY_STATE;
	user_tasks[idle_task_index].psp_value=task_stack_init(user_tasks[idle_task_index].psp_value,user_tasks[idle_task_index].task_handler);
	set_stack_canary(&user_tasks[idle_task_index], IDLE_STACK_START, SIZE_TASK_STACK);

	//enable interrupt
	enable_interrupt();
}

void init_timer_manager_stack(void)
{

	//disable interrupt
	disable_interrupt();
	user_tasks[timer_manager_index].psp_value = TIMER_STACK_START;
	user_tasks[timer_manager_index].task_handler = timer_manager;
	user_tasks[timer_manager_index].current_state = TASK_READY_STATE;
	user_tasks[timer_manager_index].psp_value=task_stack_init(user_tasks[timer_manager_index].psp_value,user_tasks[timer_manager_index].task_handler);
	set_stack_canary(&user_tasks[timer_manager_index], TIMER_STACK_START, SIZE_TASK_STACK);

	//enable interrupt
	enable_interrupt();
}


//Blocking works the same way everywhere: mark the task blocked with a wake-up tick, pend PendSV,
//and the switch happens when enable_interrupt() clears PRIMASK. The task resumes on the line after
//enable_interrupt() once unblock_tasks() makes it ready again.
//The idle task (slot 0) must never block, hence the current_task check.
void rtos_delay_tick(uint32_t tick_count)
{
	//disable interrupt
	disable_interrupt();

	if(current_task)
	{
		user_tasks[current_task].block_count = get_rtos_tick_count() + tick_count;
		user_tasks[current_task].current_state = TASK_BLOCKED_STATE;
		schedule();
	}

	//enable interrupt
	enable_interrupt();
}

void rtos_delay_ms(uint32_t ms)
{
    uint32_t tick_count = tick_in_hz*ms/1000;
    rtos_delay_tick(tick_count);
}

//Periodic delay: wakes at previous wake time + ms, not now + ms, so the period doesn't drift
//with the time the task spent running.
void rtos_delay_until_ms(uint32_t *previous_wake_time,uint32_t ms)
{
    //disable interrupt
	disable_interrupt();

	if(current_task)
	{
		user_tasks[current_task].block_count = (*previous_wake_time) + tick_in_hz*ms/1000;
		user_tasks[current_task].current_state = TASK_BLOCKED_STATE;
		*previous_wake_time = user_tasks[current_task].block_count;
		schedule();
	}

	//enable interrupt
	enable_interrupt();
}

void rtos_delay_until_absolute(uint32_t absolute_time)
{
    //disable interrupt
	disable_interrupt();

	if(current_task)
	{
		user_tasks[current_task].block_count = absolute_time;
		user_tasks[current_task].current_state = TASK_BLOCKED_STATE;
		schedule();
	}

	//enable interrupt
	enable_interrupt();
}

uint32_t get_rtos_tick_count()
{
    return get_tick_count();
}

//Called every tick from SysTick_Handler. There are no wait lists: every blocked task is polled
//and made ready if its timeout passed, a notification arrived, or the queue it waits on changed.
//Simple and O(tasks) per tick, fine for a handful of tasks.
void unblock_tasks(void)
{
	//a timer was created or re-armed: the timer manager must recompute its next expiry
	if(timer_modified)
	{
		if(user_tasks[timer_manager_index].current_state != TASK_READY_STATE)
		{
			user_tasks[timer_manager_index].current_state = TASK_READY_STATE;
		}
	}
	for(int i =1; i < next_task_index; i++)
	{
		if(user_tasks[i].current_state != TASK_READY_STATE)
		{
			if(user_tasks[i].block_count <= get_rtos_tick_count())
			{
				user_tasks[i].current_state = TASK_READY_STATE;
			}
			else if(user_tasks[i].notification_status == NOTIFICATION_PRESENT)
			{
				user_tasks[i].current_state = TASK_READY_STATE;
			}
            else if(user_tasks[i].currently_waiting_queue != (uint32_t)NULL)
            {
                if(user_tasks[i].queue_waiting_state == WAITING_ON_FULL_QUEUE)
                {
                    if(!is_queue_full((queuehandle_t)user_tasks[i].currently_waiting_queue))
                    {
                        user_tasks[i].current_state = TASK_READY_STATE;
                    }
                }
                else if(user_tasks[i].queue_waiting_state == WAITING_ON_EMPTY_QUEUE)
                {
                    if(!is_queue_empty((queuehandle_t)user_tasks[i].currently_waiting_queue))
                    {
                        user_tasks[i].current_state = TASK_READY_STATE;
                    }
                }
            }

		}
	}
}

int32_t get_psp_value(void)
{
	return user_tasks[current_task].psp_value;
}

/* this function changes SP to PSP */
//Thread mode can use MSP or PSP (CONTROL.SPSEL, bit 1). After this, the code that called it
//keeps running in Thread mode but on the current task's stack. Handlers always use MSP.
//Naked so the compiler doesn't touch the stack around the switch.
__attribute__((naked)) void switch_sp_to_psp(void)
{
	//get the value of psp of current task;
	__asm volatile("PUSH {LR}");//Preserve LR, the return address into run_scheduler()
	__asm volatile("BL get_psp_value");//R0 = saved PSP of current_task (slot 1)
	__asm volatile("MSR PSP,R0");//Initialise PSP
	__asm volatile("POP {LR}");//Pops back LR (from MSP, before the switch)

	// change SP to PSP using CONTROL register.
	__asm volatile("MOV R0,#0X02");
	__asm volatile("MSR CONTROL,R0");
	//ISB: instructions after a CONTROL write must see the new stack pointer (ARMv7-M requirement)
	__asm volatile("ISB");
	__asm volatile("BX LR");

}

void save_psp_value(uint32_t current_psp_value)
{
	 user_tasks[current_task].psp_value = current_psp_value;
}

//Round robin: the next ready task after current_task, skipping the idle task (slot 0).
//Falls back to idle only when no other task is ready. Called from PendSV_Handler.
void update_next_task(void)
{
	//Runs in PendSV for the task being switched out. log_write falls back to polled UART output in
	//handler mode, so the message still gets out; the stop leaves the red LED on.
	if(!stack_canary_intact(&user_tasks[current_task]))
	{
		LOG_ERR("sched", "stack overflow in task slot %"PRIu32" (stack bottom %p)", current_task, (void *)user_tasks[current_task].stack_limit);
		while(1);
	}

	int state =  TASK_BLOCKED_STATE;
	for(int i = 0; i < next_task_index; i++)
	{
		current_task++;
		current_task %= next_task_index;
		state = user_tasks[current_task].current_state;
		if( (state == TASK_READY_STATE) && (current_task != 0))
			break;
	}
	if(state != TASK_READY_STATE)
	{
		current_task = 0;
	}
}

void schedule(void)
{
	pend_pendsv();
}

void update_global_tick_count(void)
{
	g_tick_count++;
}

uint32_t get_tick_count(void)
{
	return g_tick_count;
}

//1 ms tick. Pends PendSV every tick, so tasks of equal state share the CPU in 1 ms slices
//(time slicing) even if they never block.
void SysTick_Handler(void)
{
	update_global_tick_count();
	unblock_tasks();
	pend_pendsv();
}

//The context switch. On entry the CPU has already pushed R0-R3, R12, LR, PC, xPSR (and S0-S15,
//FPSCR for a task that used the FPU) onto the task's PSP stack, and LR holds EXC_RETURN.
//This handler saves the rest (R4-R11, S16-S31, EXC_RETURN), switches PSP to the next task
//and returns; the CPU then unstacks the next task's hardware frame and resumes it.
//Naked: the compiler must not push anything. The C functions called here may clobber R0-R3 and R12,
//which is fine because those are already in the hardware frame.
__attribute__ ((naked)) void PendSV_Handler(void)
{
	/* Save the context of current task */

	//1. Get current running task's PSP value
	__asm volatile("MRS R0, PSP");
	//2. EXC_RETURN bit 4 clear: the task used the FPU, hardware stacked S0-S15, save S16-S31
	__asm volatile("TST LR, #0x10");
	__asm volatile("IT EQ");
	__asm volatile("VSTMDBEQ R0!, {S16-S31}");
	//3. Store SF2 (R4 to R11) and this task's EXC_RETURN
	__asm volatile("STMDB R0!,{R4-R11, LR}");

	//4. Save the current value of PSP
	__asm volatile("BL save_psp_value");

	/*Retrieve the context of next task */

	//1. Decide next task to run
	__asm volatile("BL update_next_task");
	//2. get its past PSP value
	__asm volatile("BL get_psp_value");
	//3. Retrieve SF2 (R4 to R11) and the next task's EXC_RETURN
	__asm volatile("LDMIA R0!,{R4-R11, LR}");
	//4. Restore S16-S31 if the next task has an FP frame
	__asm volatile("TST LR, #0x10");
	__asm volatile("IT EQ");
	__asm volatile("VLDMIAEQ R0!, {S16-S31}");
	//5. Update PSP and exit
	__asm volatile("MSR PSP, R0");

	//Returns to the next task with its own EXC_RETURN
	__asm volatile("BX LR");
}

TCB_t * get_current_task_tcb()
{
    return &user_tasks[current_task];
}