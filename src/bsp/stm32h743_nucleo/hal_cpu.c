
#include "hal_cpu.h"
#include "rtos.h"
#include "stm32h743xx.h"

#define DUMMY_XPSP			0x01000000U
#define EXC_RETURN_THREAD_PSP	0xFFFFFFFDU

//STM32H7 implements 4 priority bits (upper nibble), 0xF0 is the lowest priority
#define LOWEST_EXCEPTION_PRIORITY	0xF0U
#define SHPR_PENDSV			10U
#define SHPR_SYSTICK		11U

uint32_t SystemCoreClock = HSI_CLK;

static uint32_t critical_nesting = 0;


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

void init_scheduler_exception_priorities(void)
{
	SCB->SHPR[SHPR_PENDSV]  = LOWEST_EXCEPTION_PRIORITY;
	SCB->SHPR[SHPR_SYSTICK] = LOWEST_EXCEPTION_PRIORITY;
}

void __disable_irq(void)
{
	__asm volatile ("cpsid i" : : : "memory");
}

void init_systick_timer(uint32_t tick_hz)
{
	//Systick timer is 24bit
	uint32_t count_value = (SYSTICK_TIM_CLK/tick_hz) - 1;

	//load the value in to SVR
	WRITE_REG(SYSTICK->RVR,0,count_value,0xFFFFFF);

	//do some settings
	SET_BIT(SYSTICK->CSR,1);  // Enables SysTick exception request.
	SET_BIT(SYSTICK->CSR,2);  // Indicates the clock source to	Processor clock (Internal)

	//start systick
	SET_BIT(SYSTICK->CSR,0);  // Enables the counter
}

__attribute__((naked)) void init_scheduler_stack(uint32_t sched_top_of_stack)
{
	__asm  volatile("MSR MSP,%0": : "r" (sched_top_of_stack) : );
	__asm  volatile("BX LR");
}

void pend_pendsv()
{
	//pend the pendsv exception
	SET_BIT(SCB->ICSR,28);
}

uint32_t task_stack_init(uint32_t psp_value, void (*task_handler)(void* parameters))
{
	uint32_t *pPSP;
	pPSP = (uint32_t *)psp_value;

	pPSP--;//XPSR
	*pPSP = DUMMY_XPSP;//0x00100000

	pPSP--;//PC
	*pPSP = (uint32_t) task_handler;

	pPSP--;//LR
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