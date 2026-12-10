#include "hal_cpu.h"
#include "cortexm7.h"
#include "led.h"
#include "log.h"

//Red LED blink count per fault, repeated after a pause; readable without a terminal or debugger
#define FAULT_HARD		1
#define FAULT_MEMMANAGE	2
#define FAULT_BUS		3
#define FAULT_USAGE		4

#define FAULT_BLINK_MS	200
#define FAULT_PAUSE_MS	1000

//CFSR = UFSR (31:16) | BFSR (15:8) | MMFSR (7:0)
#define CFSR_MMARVALID	(1U << 7)
#define CFSR_BFARVALID	(1U << 15)
#define UFSR_UNDEFINSTR	(1U << 0)
#define UFSR_INVSTATE	(1U << 1)
#define UFSR_INVPC		(1U << 2)
#define UFSR_NOCP		(1U << 3)
#define UFSR_UNALIGNED	(1U << 8)
#define UFSR_DIVBYZERO	(1U << 9)
#define HFSR_FORCED		(1U << 30)


//MemManage, BusFault and UsageFault are disabled after reset, so these faults escalate to HardFault.
//Enabling them in SHCSR gives each its own handler and status bits in CFSR.
//CCR.DIV_0_TRP (bit 4): integer divide by zero faults instead of returning 0.
void enable_processor_faults(void)
{

	SET_BIT(SCB->SHCSR,16);   //mem manage
	SET_BIT(SCB->SHCSR,17);   //bus fault
	SET_BIT(SCB->SHCSR,18);   //usage fault


	//enable divide by zero trap
	SET_BIT(SCB->CCR,4);
}

static const char * const fault_name[] = {"?", "HardFault", "MemManage", "BusFault", "UsageFault"};

static const char * usage_fault_reason(uint32_t ufsr)
{
	if(ufsr & UFSR_UNDEFINSTR) return "undefined instruction";
	if(ufsr & UFSR_INVSTATE)   return "invalid state (Thumb bit clear)";
	if(ufsr & UFSR_INVPC)      return "invalid EXC_RETURN";
	if(ufsr & UFSR_NOCP)       return "coprocessor disabled";
	if(ufsr & UFSR_UNALIGNED)  return "unaligned access";
	if(ufsr & UFSR_DIVBYZERO)  return "divide by zero";
	return "unknown";
}

//Never returns. Busy waits only, so it works even when the fault is inside the scheduler.
static void fault_blink_forever(uint32_t count)
{
	turn_off_all_leds();
	while(1)
	{
		for(uint32_t i = 0; i < count; i++)
		{
			turn_on_led(RED);
			busy_delay_ms(FAULT_BLINK_MS);
			turn_off_led(RED);
			busy_delay_ms(FAULT_BLINK_MS);
		}
		busy_delay_ms(FAULT_PAUSE_MS);
	}
}

//frame: hardware-stacked R0, R1, R2, R3, R12, LR, PC, xPSR. Stacked PC is the faulting
//instruction (for precise faults); look it up in firmware.list.
void fault_report(uint32_t *frame, uint32_t fault, uint32_t exc_return)
{
	uint32_t cfsr = SCB->CFSR;
	uint32_t ufsr = cfsr >> 16;

	LOG_ERR("fault", "%s CFSR=0x%08lx HFSR=0x%08lx", fault_name[fault], cfsr, SCB->HFSR);
	if(fault == FAULT_USAGE)
	{
		LOG_ERR("fault", "  UsageFault: %s", usage_fault_reason(ufsr));
	}
	if(fault == FAULT_HARD && (SCB->HFSR & HFSR_FORCED))
	{
		LOG_ERR("fault", "  escalated from a configurable fault (see CFSR)");
	}
	if(cfsr & CFSR_MMARVALID)
	{
		LOG_ERR("fault", "  MMFAR=0x%08lx", SCB->MMFAR);
	}
	if(cfsr & CFSR_BFARVALID)
	{
		LOG_ERR("fault", "  BFAR=0x%08lx", SCB->BFAR);
	}
	LOG_ERR("fault", "  frame %p on %s", (void *)frame, (exc_return & 4U) ? "PSP (task)" : "MSP (main/handler)");
	LOG_ERR("fault", "  R0=0x%08lx R1=0x%08lx R2=0x%08lx R3=0x%08lx", frame[0], frame[1], frame[2], frame[3]);
	LOG_ERR("fault", "  R12=0x%08lx LR=0x%08lx PC=0x%08lx xPSR=0x%08lx", frame[4], frame[5], frame[6], frame[7]);

	fault_blink_forever(fault);
}

//Naked entry shared by all four handlers: EXC_RETURN bit 2 tells which stack holds the frame
//(0 = MSP: main or a handler, 1 = PSP: an RTOS task). r0 = frame, r1 = fault number, r2 = EXC_RETURN.
#define FAULT_ENTRY(handler, fault_number)		\
__attribute__ ((naked)) void handler(void)		\
{												\
	__asm ("TST LR, #4");						\
	__asm ("ITE EQ");							\
	__asm ("MRSEQ r0, MSP");					\
	__asm ("MRSNE r0, PSP");					\
	__asm ("MOV r1, #" #fault_number);			\
	__asm ("MOV r2, LR");						\
	__asm ("B fault_report");					\
}

FAULT_ENTRY(HardFault_Handler,  1)
FAULT_ENTRY(MemManage_Handler,  2)
FAULT_ENTRY(BusFault_Handler,   3)
FAULT_ENTRY(UsageFault_Handler, 4)
