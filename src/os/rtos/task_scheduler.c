/*
 * Custom RTOS scheduler: fixed priorities, round robin among equal priorities, 1 ms tick, preemptive.
 *
 * - SysTick_Handler: counts ticks, wakes tasks whose wait timed out, pends PendSV.
 * - Blocking (port_wait, used by the objects in src/os/kernel) marks the task blocked and pends PendSV.
 * - PendSV_Handler: saves the running task's registers on its own stack (PSP),
 *   picks the next task, restores its registers and returns into it.
 *
 * Tasks run in Thread mode on PSP; handlers and the scheduler use MSP.
 * Also implements the kernel port (kernel.h) and the task part of rtos.h; the queues, semaphores
 * and so on are in src/os/kernel. CPU details (PRIMASK, SysTick, first stack frame) are in
 * src/bsp/h7/hal_cpu.c. Target h7-rtos.
 *
 * Docs: src/walkthrough.md "5. How a queue send works", "6. How a task switch happens";
 *       src/os/rtos/scheduler.md (all of it); ARMv7-M ARM "exception entry and return" for the
 *       hardware frame and EXC_RETURN; PM0253 for PendSV, SysTick, CONTROL and PSP/MSP.
 */

#include "rtos.h"
#include "hal_cpu.h"
#include <stddef.h>
#include <inttypes.h>
#include "log.h"
#include "task_scheduler.h"


static void idle_task(void* parameters); //Idle task


//hal_cpu.c: MSP = sched_top_of_stack (the handlers' stack from now on)
__attribute__((naked)) void init_scheduler_stack(uint32_t sched_top_of_stack);
__attribute__((naked)) void switch_sp_to_psp(void);
//hal_cpu.c: sets PendSV pending; it runs as soon as no higher priority exception or PRIMASK blocks it
void pend_pendsv();
static void init_task(TCB_t *tcb, void (*task_handler)(void*), const char *name, uint32_t stack_top, uint32_t stack_size, uint8_t priority);
static void schedule(void);


//Fixed slots: 0 = idle task, 1 = software timer manager, 2.. = tasks from create_task()
#define IDLE_SLOT	0U
#define TIMER_SLOT	1U
TCB_t user_tasks[MAX_TASKS];
//Ticks since run_scheduler() started SysTick; written only by SysTick_Handler
volatile uint32_t g_tick_count = 0;
//Index of the running task. Starts at 1: run_scheduler() runs the timer manager first.
uint32_t current_task = TIMER_SLOT;
//Top of stack for the next create_task(); stacks are carved downwards from FIRST_STACK_START.
//Must stay 8-byte aligned (AAPCS), so stack sizes are multiples of 8.
uint32_t next_task_start = FIRST_STACK_START;
//Next free slot; also the number of slots in use, which update_next_task() scans
uint8_t next_task_index = 2;
//Set just before SysTick starts: blocking calls and port_current_task() need a running scheduler
static bool scheduler_running = false;
//cpu_cycles() when current_task was switched in; its run_time grows by the difference at switch-out
static uint64_t switched_in;
//Tasks blocked with a time limit, soonest first (timeout_list.h). KERNEL_WAIT_FOREVER waits aren't on it.
static timeout_node_t *timeout_list = NULL;

//The TCB that contains this timeout node: the node is the TCB's "timeout" member, so step back by
//that member's offset (the container_of idiom). Keeps timeout_list.h free of TCB_t.
static TCB_t *tcb_of_timeout(timeout_node_t *node)
{
	return (TCB_t *)((char *)node - offsetof(TCB_t, timeout));
}

//Every stack is filled with a known word when the task is created. Words still holding it were
//never used, which gives the high-water mark (get_task_stack_usage). The lowest few must always
//hold it: a task that runs past the end of its stack overwrites them (and then the next task's
//saved context, which shows up later as a random fault). Checking them on every switch-out
//catches it close to the cause. Several words, because a large local buffer can skip over one.
#define STACK_FILL			0xA5A5A5A5U
#define STACK_CANARY_WORDS	8

//Records the stack bounds in the TCB and fills the whole stack with STACK_FILL
static void paint_stack(TCB_t *tcb, uint32_t stack_top, uint32_t stack_size)
{
	tcb->stack_limit = (uint32_t *)(stack_top - stack_size);
	tcb->stack_size = stack_size;
	for(uint32_t i = 0; i < stack_size / 4U; i++)
	{
		tcb->stack_limit[i] = STACK_FILL;
	}
}

//false when any of the STACK_CANARY_WORDS lowest words was overwritten: the task overflowed its stack
static bool stack_canary_intact(const TCB_t *tcb)
{
	for(int i = 0; i < STACK_CANARY_WORDS; i++)
	{
		if(tcb->stack_limit[i] != STACK_FILL)
		{
			return false;
		}
	}
	return true;
}

//Stacks grow down, so the bottom of the stack is touched last. Count the words at the bottom that
//still hold STACK_FILL: those were never written. Everything above them has been used at some point.
bool get_task_stack_usage(taskhandle_t task, uint32_t *used, uint32_t *size)
{
	const TCB_t *tcb = task;
	uint32_t untouched_words = 0;
	while(untouched_words < tcb->stack_size / 4U && tcb->stack_limit[untouched_words] == STACK_FILL)
	{
		untouched_words++;
	}
	*size = tcb->stack_size;
	*used = tcb->stack_size - untouched_words * 4U;
	return true;
}

//Slot 1 is always the timer manager
taskhandle_t get_timer_task(void)
{
	return &user_tasks[TIMER_SLOT];
}

//Copied in one critical section, so the states are a consistent snapshot. The caller is
//current_task; every other READY task waits for the CPU.
uint32_t get_task_list(task_info_t *list, uint32_t max)
{
	port_enter_critical();
	uint32_t count = next_task_index;
	for(uint32_t i = 0; (i < count) && (i < max); i++)
	{
		const TCB_t *tcb = &user_tasks[i];
		list[i].handle = (taskhandle_t)tcb;
		list[i].name = tcb->k.name;
		list[i].priority = tcb->k.priority;
		list[i].run_time = tcb->run_time;
		if(i == current_task)
		{
			list[i].state = TASK_STATE_RUNNING;
			list[i].run_time += cpu_cycles() - switched_in;	//the slice running now
		}
		else
		{
			list[i].state = (tcb->current_state == TASK_READY_STATE) ? TASK_STATE_READY : TASK_STATE_BLOCKED;
		}
	}
	port_exit_critical();
	return count;
}

uint64_t get_run_time_now(void)
{
	return cpu_cycles();
}

//Runs when no other task is ready, so it must never block. A WFI here would let the core sleep until the next interrupt (see docs/roadmap.md).
static void idle_task(void* parameters)
{
	while(1);
}

char * get_rtos_name(void)
{
	return "CustomRTOS";
}

//Never returns. Called from main() on MSP (initial stack from the vector table).
void run_scheduler(void)
{
	init_scheduler_exception_priorities();

	//Build the fake initial frames for the two built-in tasks
	init_task(&user_tasks[IDLE_SLOT], idle_task, "idle", IDLE_STACK_START, SIZE_TASK_STACK, RTOS_PRIORITY_IDLE);
	init_task(&user_tasks[TIMER_SLOT], timer_manager, "timer", TIMER_STACK_START, SIZE_TASK_STACK, RTOS_PRIORITY_MAX);

	//Handlers get their own stack at the top of DTCM. run_scheduler keeps running after this:
	//it has no locals and never returns, so the frame it left on the old stack is not used again.
	init_scheduler_stack(SCHED_STACK_START);

	//Thread mode now uses PSP = slot 1's stack, so the code below already runs "as" slot 1
	switch_sp_to_psp();

	//Start the tick last: a PendSV before the switch to PSP would save context to PSP = 0
	switched_in = cpu_cycles();
	scheduler_running = true;
	rtos_end_init_phase();
	init_systick_timer(TICK_HZ);

	//Slot 1 (timer manager) is started by a plain call, not by an exception return,
	//so the fake frame built for it is never popped. Every other task starts through PendSV.
	user_tasks[TIMER_SLOT].task_handler(NULL);
}

//Fills in a TCB, paints its stack and builds the fake exception frame that PendSV "returns" into
//the first time the task runs (task_stack_init in hal_cpu.c). The task starts READY.
static void init_task(TCB_t *tcb, void (*task_handler)(void*), const char *name, uint32_t stack_top, uint32_t stack_size, uint8_t priority)
{
	tcb->k.name = name;
	tcb->k.priority = priority;
	tcb->k.notify_value = 0;
	tcb->k.notify_pending = false;
	tcb->task_handler = task_handler;
	tcb->current_state = TASK_READY_STATE;
	tcb->wait_object = NULL;
	tcb->timeout.next = NULL;
	tcb->timeout.listed = false;
	tcb->run_time = 0;
	paint_stack(tcb, stack_top, stack_size);
	tcb->psp_value = task_stack_init(stack_top, task_handler);
}

//stack_size is in bytes, a multiple of 8. The handle returned is the TCB pointer.
taskhandle_t create_task(void (*task_handler)(void*), const char *name, uint16_t stack_size, uint8_t priority)
{
	if(!rtos_require_create_allowed("create_task"))
	{
		return NULL;
	}
	if(stack_size % 8U != 0 || stack_size < MIN_TASK_STACK)
	{
		LOG_ERR("sched", "%s: stack size %u must be a multiple of 8 and >= %u", name, (unsigned)stack_size, MIN_TASK_STACK);
		return NULL;
	}
	if(priority > RTOS_PRIORITY_MAX)
	{
		LOG_WRN("sched", "%s: priority %u above RTOS_PRIORITY_MAX, using %u", name, (unsigned)priority, RTOS_PRIORITY_MAX);
		priority = RTOS_PRIORITY_MAX;
	}

	TCB_t *tcb = NULL;
	disable_interrupt();
	if(next_task_index < MAX_TASKS && next_task_start - stack_size >= SRAM_START)
	{
		tcb = &user_tasks[next_task_index];
		init_task(tcb, task_handler, name, next_task_start, stack_size, priority);
		next_task_start -= stack_size;
		next_task_index++;
	}
	enable_interrupt();

	if(tcb == NULL)
	{
		LOG_ERR("sched", "%s: no free task slot (MAX_TASKS) or DTCM stack space", name);
	}
	return tcb;
}

//A 32-bit read is atomic on Cortex-M, so no critical section is needed
uint32_t get_rtos_tick_count(void)
{
	return g_tick_count;
}

/*
 * Port for src/os/kernel (see kernel.h). The critical section is PRIMASK, which also masks
 * SysTick and PendSV, so nothing can switch tasks or change task states inside it.
 */
void port_enter_critical(void)
{
	disable_interrupt();
}

void port_exit_critical(void)
{
	enable_interrupt();
}

//NULL before run_scheduler(): main() is not a task
kernel_task_t *port_current_task(void)
{
	return scheduler_running ? &user_tasks[current_task].k : NULL;
}

//Marks the task blocked and pends PendSV. The switch happens in enable_interrupt(), when PRIMASK
//clears; the task resumes on the next line once SysTick (timeout) or port_wake() made it ready.
//That only works at nesting depth 1: with an outer critical section still open, PendSV stays masked.
void port_wait(const void *object, uint32_t ticks)
{
	TCB_t *self = &user_tasks[current_task];
	if(!scheduler_running || current_task == IDLE_SLOT || get_interrupt_nesting() != 1U)
	{
		kernel_fatal("blocking call before run_scheduler, from the idle task, or inside a critical section");
	}
	self->wait_object = object;
	if(ticks != KERNEL_WAIT_FOREVER)
	{
		timeout_list_insert(&timeout_list, &self->timeout, g_tick_count, ticks);
	}
	self->current_state = TASK_BLOCKED_STATE;
	schedule();
	enable_interrupt();
	disable_interrupt();
}

//Readies the waiters; switches at once only if one of them outranks the running task,
//otherwise it runs when it gets its turn
void port_wake(const void *object)
{
	bool preempt = false;
	for(uint32_t i = TIMER_SLOT; i < next_task_index; i++)
	{
		TCB_t *tcb = &user_tasks[i];
		if(tcb->current_state == TASK_BLOCKED_STATE && object != NULL && tcb->wait_object == object)
		{
			tcb->current_state = TASK_READY_STATE;
			tcb->wait_object = NULL;
			timeout_list_remove(&timeout_list, &tcb->timeout);	//woken early: its timeout no longer applies
			if(tcb->k.priority > user_tasks[current_task].k.priority)
			{
				preempt = true;
			}
		}
	}
	if(preempt)
	{
		schedule();
	}
}

//Called every tick from SysTick_Handler, after the tick count moved on. Only the head of the sorted
//timeout list can be due, so a tick where nobody wakes costs one comparison.
static void wake_timed_out_tasks(void)
{
	timeout_node_t *node;
	while((node = timeout_list_pop_due(&timeout_list, g_tick_count)) != NULL)
	{
		TCB_t *tcb = tcb_of_timeout(node);
		tcb->current_state = TASK_READY_STATE;
		tcb->wait_object = NULL;
	}
}

//Saved PSP of current_task. Called from the naked asm in switch_sp_to_psp and PendSV_Handler
//(result in R0, as the AAPCS returns it).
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

//Stores the switched-out task's PSP, after PendSV_Handler pushed its registers. Argument in R0.
void save_psp_value(uint32_t current_psp_value)
{
	 user_tasks[current_task].psp_value = current_psp_value;
}

//The highest priority ready task. Among equal priorities the search starts after current_task,
//so they take turns (round robin); the current task is checked last and keeps running only if no
//other task of its priority is ready. The idle task (slot 0) runs only when nothing else is ready.
//Called from PendSV_Handler.
void update_next_task(void)
{
	//Runs in PendSV for the task being switched out. log_write falls back to polled UART output in
	//handler mode, so the message still gets out; the stop leaves the red LED on.
	if(!stack_canary_intact(&user_tasks[current_task]))
	{
		LOG_ERR("sched", "stack overflow in task %s (stack bottom %p)", user_tasks[current_task].k.name, (void *)user_tasks[current_task].stack_limit);
		cpu_halt();
	}

	//CPU use: the slice that ends here belongs to the task switched out (SysTick pends PendSV
	//every tick, so this runs at least once a ms and cpu_cycles() sees every wrap)
	uint64_t now = cpu_cycles();
	user_tasks[current_task].run_time += now - switched_in;
	switched_in = now;

	uint32_t next = IDLE_SLOT;
	for(uint32_t n = 1; n <= next_task_index; n++)
	{
		uint32_t i = (current_task + n) % next_task_index;
		if(i == IDLE_SLOT || user_tasks[i].current_state != TASK_READY_STATE)
		{
			continue;
		}
		if(next == IDLE_SLOT || user_tasks[i].k.priority > user_tasks[next].k.priority)
		{
			next = i;
		}
	}
	current_task = next;
}

//Asks for a task switch. PendSV has the lowest priority, so the switch happens once every other
//handler has finished and PRIMASK is clear.
static void schedule(void)
{
	pend_pendsv();
}

//1 ms tick. Pends PendSV every tick, so ready tasks of the same priority share the CPU in 1 ms
//slices (time slicing) even if they never block.
void SysTick_Handler(void)
{
	g_tick_count++;
	wake_timed_out_tasks();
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
