/*
 * Cortex-M7 CPU services used by the custom RTOS: critical sections (PRIMASK),
 * SysTick, PendSV, exception priorities and the initial stack frame of a task.
 * Interface: hal_cpu.h. The scheduler that uses them: src/os/rtos/task_scheduler.c.
 *
 * Docs: docs/design/custom_rtos.md (how these fit together, the fake first frame);
 *       PM0253 (PRIMASK, SysTick registers, SCB SHPR/ICSR); ARMv7-M ARM (exception stack frame).
 */

#include "hal_cpu.h"
#include "hal_usart.h"
#include "rtos.h"
#include "stm32h743xx.h"

//xPSR with only the T (Thumb) bit set. Cortex-M only runs Thumb code; T=0 on exception return faults (INVSTATE).
#define DUMMY_XPSP			0x01000000U
//EXC_RETURN value: return to Thread mode, use PSP, basic frame (no FPU registers stacked)
#define EXC_RETURN_THREAD_PSP	0xFFFFFFFDU

//STM32H7 implements 4 priority bits (upper nibble), 0xF0 is the lowest priority
#define LOWEST_EXCEPTION_PRIORITY	0xF0U
//Byte index in SCB->SHPR of each handler's priority (see init_scheduler_exception_priorities)
#define SHPR_PENDSV			10U
#define SHPR_SYSTICK		11U

//CPU clock in Hz, the CMSIS name. HSI after reset; hal_clock_init() updates it.
uint32_t SystemCoreClock = HSI_CLK;

//Depth of nested disable_interrupt() calls. Global, not per task: a task only
//switches out when this is 0, because PendSV is masked while PRIMASK is set.
static uint32_t critical_nesting = 0;


//PRIMASK=1 masks every exception with configurable priority (all IRQs, SysTick, PendSV).
//NMI and HardFault still run.
void disable_interrupt()
{
	__asm volatile ("cpsid i" : : : "memory");
	critical_nesting++;
}

//Interrupts are re-enabled only when the outermost critical section ends.
//A task must not block (delay, wait) inside a critical section: PendSV can't run until it ends.
void enable_interrupt()
{
	if(critical_nesting > 0)
	{
		critical_nesting--;
		if(critical_nesting == 0)
		{
			__asm volatile ("cpsie i" : : : "memory");
		}
	}
}

//port_wait() checks this is 1: blocking deeper inside nested critical sections would never switch
uint32_t get_interrupt_nesting(void)
{
	return critical_nesting;
}

//The log line that explains the stop may still be in the UART ring: send it by polling,
//since the TX interrupt can't run any more
void cpu_halt(void)
{
	__asm volatile ("cpsid i" : : : "memory");
	(void)driver_ioctl(&hal_usart_console, HAL_USART_IOCTL_FLUSH, NULL);
	while(1)
	{
	}
}

//SHPR[n] holds the priority of system handler n+4: SHPR[10] = PendSV (14), SHPR[11] = SysTick (15).
//Both at the lowest level: they never preempt each other or any peripheral IRQ, so a context
//switch only happens once all other interrupt work is done.
void init_scheduler_exception_priorities(void)
{
	SCB->SHPR[SHPR_PENDSV]  = LOWEST_EXCEPTION_PRIORITY;
	SCB->SHPR[SHPR_SYSTICK] = LOWEST_EXCEPTION_PRIORITY;
}

//SysTick is a 24-bit down counter in the core. It counts RVR..0, then reloads and raises
//the SysTick exception, so the period is (RVR + 1) clock cycles of the CPU clock.
//64 MHz HSI / 1000 Hz - 1 = 63999, 400 MHz PLL / 1000 Hz - 1 = 399999: both fit in 24 bits.
void init_systick_timer(uint32_t tick_hz)
{
	//Systick timer is 24bit
	uint32_t count_value = (SystemCoreClock/tick_hz) - 1;

	//load the value in to SVR
	WRITE_REG(SYSTICK->RVR,0,count_value,0xFFFFFF);

	//do some settings
	SET_BIT(SYSTICK->CSR,1);  // Enables SysTick exception request.
	SET_BIT(SYSTICK->CSR,2);  // Indicates the clock source to	Processor clock (Internal)

	//start systick
	SET_BIT(SYSTICK->CSR,0);  // Enables the counter
}

//Moves MSP (used by handlers) to the scheduler stack in DTCM. Naked: no prologue may push to
//the old stack, R0 holds the argument per AAPCS.
__attribute__((naked)) void init_scheduler_stack(uint32_t sched_top_of_stack)
{
	__asm  volatile("MSR MSP,%0": : "r" (sched_top_of_stack) : );
	__asm  volatile("BX LR");
}

//ICSR.PENDSVSET (bit 28). PendSV runs as soon as nothing of equal or higher priority is
//active and PRIMASK is clear, which makes it a safe place to switch tasks.
void pend_pendsv()
{
	//pend the pendsv exception
	SET_BIT(SCB->ICSR,28);
}

/*
 * Builds the stack a task would have if it had been interrupted just before its first
 * instruction, so PendSV_Handler can start it with the normal "restore and return" path.
 * Returns the new top of stack (lowest address) to store in the TCB.
 *
 *   high address  psp_value
 *                 xPSR = 0x01000000    hardware frame, unstacked by the CPU
 *                 PC   = task_handler  on exception return
 *                 LR
 *                 R12, R3, R2, R1, R0
 *                 EXC_RETURN           software frame, restored by PendSV_Handler
 *                 R11 .. R4            with LDMIA {R4-R11, LR}
 *   low address   <- returned PSP
 */
uint32_t task_stack_init(uint32_t psp_value, void (*task_handler)(void* parameters))
{
	uint32_t *pPSP;
	pPSP = (uint32_t *)psp_value;

	pPSP--;//XPSR
	*pPSP = DUMMY_XPSP;

	pPSP--;//PC, where the task starts. A Thumb function pointer has bit 0 set; a stacked PC must
	       //have it clear (odd values are UNPREDICTABLE on exception return), Thumb state comes from xPSR.T
	*pPSP = (uint32_t) task_handler & ~1U;

	pPSP--;//LR of the task: tasks never return, so this is only reached on a bug (it faults)
	*pPSP = EXC_RETURN_THREAD_PSP;

	for(int j=0; j < 5; j++)//R12, R3, R2, R1, R0
	{
		pPSP--;
		*pPSP = 0;
	}

	//Software saved frame, popped by PendSV_Handler with LDMIA {R4-R11, LR}
	pPSP--;//EXC_RETURN: thread mode, PSP, no FP frame
	*pPSP = EXC_RETURN_THREAD_PSP;

	for(int j=0; j < 8; j++)//R11 - R4
	{
		pPSP--;
		*pPSP = 0;
	}
	return (uint32_t)pPSP;
}

//DWT cycle counter. On Cortex-M7 the DWT is locked after reset: write the key to LAR first.
#define DEMCR			(*(volatile uint32_t *)0xE000EDFCU)	//Debug Exception and Monitor Control
#define DEMCR_TRCENA	(1U << 24)							//powers the DWT and ITM blocks
#define DWT_CTRL		(*(volatile uint32_t *)0xE0001000U)	//bit 0 CYCCNTENA starts the counter
#define DWT_CYCCNT		(*(volatile uint32_t *)0xE0001004U)	//counts CPU clock cycles, wraps at 2^32
#define DWT_LAR			(*(volatile uint32_t *)0xE0001FB0U)	//lock access register
#define DWT_LAR_KEY		0xC5ACCE55U							//value that unlocks writes to the DWT

//Busy wait on the cycle counter: no SysTick or scheduler needed, so it also works before
//run_scheduler and inside fault handlers. Unsigned subtraction handles CYCCNT wrap-around.
void busy_delay_ms(uint32_t ms)
{
	DEMCR |= DEMCR_TRCENA;
	DWT_LAR = DWT_LAR_KEY;
	DWT_CTRL |= 1U;	//CYCCNTENA

	const uint32_t cycles_per_ms = SystemCoreClock / 1000U;
	while(ms--)
	{
		uint32_t start = DWT_CYCCNT;
		while((DWT_CYCCNT - start) < cycles_per_ms)
		{
		}
	}
}