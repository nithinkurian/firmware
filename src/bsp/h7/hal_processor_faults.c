/*
 * CPU fault handlers (HardFault, MemManage, BusFault, UsageFault) and the fault report they print.
 * Interface: hal_processor_faults.h. Each handler logs the fault status registers and the stacked
 * registers, then blinks the red LED forever (count = which fault).
 *
 * The report is designed to be decoded on the host:
 *
 *   ./build.sh decode h7-rtos      (paste the "fault" lines, then Ctrl-D)
 *
 * turns PC, LR and the trace addresses into function, file:line and source text. It checks the
 * ELF's GNU build ID against the "build" line, so a dump from another build (rebuilt with other
 * options, not reflashed) is reported instead of decoded wrongly.
 *
 * Docs: src/bsp/h7/startup/startup.md "Faults"; docs/guides/demos.md (DEMO=fault_* to trigger one);
 *       PM0253 "Fault handling" (CFSR bit meanings, MMFAR, BFAR, HFSR); ARMv7-M ARM (stack frame).
 */

#include "hal_cpu.h"
#include "cortexm7.h"
#include "led.h"
#include "log.h"
#include "hal_board.h"
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <inttypes.h>

//Red LED blink count per fault, repeated after a pause; readable without a terminal or debugger
#define FAULT_HARD		1
#define FAULT_MEMMANAGE	2
#define FAULT_BUS		3
#define FAULT_USAGE		4

#define FAULT_BLINK_MS	200		//on and off time of one blink
#define FAULT_PAUSE_MS	1000	//gap between repeats of the count

#define CFSR_MMARVALID	(1U << 7)	//MMFAR holds the address that caused the MemManage fault
#define CFSR_BFARVALID	(1U << 15)	//BFAR holds the address that caused the BusFault
#define HFSR_VECTTBL	(1U << 1)	//HardFault: bus error reading the vector table
#define HFSR_FORCED		(1U << 30)	//HardFault escalated from a disabled or failing configurable fault

#define EXC_RETURN_SPSEL	(1U << 2)	//1 = frame on PSP
#define EXC_RETURN_FTYPE	(1U << 4)	//0 = extended frame with S0-S15, FPSCR
#define XPSR_STACK_ALIGN	(1U << 9)	//1 = a padding word was added to align the frame

#define FLASH_START		0x08000000U	//code starts here (bank 1); with _etext bounds a code address
#define TRACE_MAX		8			//return addresses printed in the "trace" line
#define TRACE_SCAN_WORDS	256		//stack words searched above the frame for those addresses

//Linker symbol: end of code in flash
extern const uint32_t _etext;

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

//Indexed by FAULT_*
static const char * const fault_name[] = {"?", "HardFault", "MemManage", "BusFault", "UsageFault"};

//CFSR = UFSR (31:16) | BFSR (15:8) | MMFSR (7:0). The *VALID bits only qualify MMFAR/BFAR.
typedef struct
{
	uint8_t bit;
	const char *name;
	const char *hint;
} cfsr_bit_t;

static const cfsr_bit_t cfsr_bits[] =
{
	{0,  "IACCVIOL",    "instruction fetch from a non-executable/protected region (bad function pointer?)"},
	{1,  "DACCVIOL",    "data access violates the MPU (address in MMFAR)"},
	{3,  "MUNSTKERR",   "MPU fault while unstacking on exception return"},
	{4,  "MSTKERR",     "MPU fault while stacking on exception entry (stack overflow?)"},
	{5,  "MLSPERR",     "MPU fault during lazy FPU state save"},
	{8,  "IBUSERR",     "bus error on instruction fetch (jump to invalid address?)"},
	{9,  "PRECISERR",   "bus error on data access at BFAR; PC is the faulting instruction"},
	{10, "IMPRECISERR", "bus error on a buffered write; PC is somewhere after the store"},
	{11, "UNSTKERR",    "bus error while unstacking on exception return (corrupted SP?)"},
	{12, "STKERR",      "bus error while stacking on exception entry (SP outside RAM: overflow?)"},
	{13, "LSPERR",      "bus error during lazy FPU state save"},
	{16, "UNDEFINSTR",  "undefined instruction (data executed as code, corrupted PC?)"},
	{17, "INVSTATE",    "Thumb bit clear: branch to an even address or xPSR.T = 0"},
	{18, "INVPC",       "invalid EXC_RETURN on exception return (corrupted stack or saved context)"},
	{19, "NOCP",        "coprocessor (FPU) used while disabled in CPACR"},
	{24, "UNALIGNED",   "unaligned access with CCR.UNALIGN_TRP set, or LDM/STRD unaligned"},
	{25, "DIVBYZERO",   "integer divide by zero with CCR.DIV_0_TRP set"},
};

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

//End of the RAM region holding addr, or 0 if addr is not in a RAM used for stacks.
//Reading outside these would fault again inside the fault handler.
static uint32_t stack_region_end(uint32_t addr)
{
	if(addr >= 0x20000000U && addr < 0x20020000U) return 0x20020000U;	//DTCM: custom RTOS task stacks
	if(addr >= 0x24000000U && addr < 0x24080000U) return 0x24080000U;	//AXI SRAM: MSP, FreeRTOS heap
	return 0;
}

//Could value be a return address into our code? Used to pick likely callers out of stack words;
//data that happens to look like a code address gives false entries, hence "possible" call chain.
static bool is_code_address(uint32_t value)
{
	return (value >= FLASH_START) && (value < (uint32_t)&_etext);
}

//One line per CFSR bit that is set: its name and what usually causes it
static void log_cfsr_bits(uint32_t cfsr)
{
	for(uint32_t i = 0; i < sizeof(cfsr_bits)/sizeof(cfsr_bits[0]); i++)
	{
		if(cfsr & (1U << cfsr_bits[i].bit))
		{
			LOG_ERR("fault", "  %s: %s", cfsr_bits[i].name, cfsr_bits[i].hint);
		}
	}
}

//Return addresses left on the stack above the frame: Thumb code addresses (bit 0 set) inside flash.
//At -O0 every function pushes LR, so this is usually the call chain, innermost first. Stale values
//from earlier calls can show up too, hence "possible".
static void log_stack_trace(const uint32_t *frame, uint32_t exc_return)
{
	uint32_t frame_words = (exc_return & EXC_RETURN_FTYPE) ? 8U : 26U;
	if(frame[7] & XPSR_STACK_ALIGN)
	{
		frame_words++;
	}
	const uint32_t *p = frame + frame_words;
	const uint32_t *end = (const uint32_t *)stack_region_end((uint32_t)frame);

	char line[TRACE_MAX * 11 + 1];
	size_t used = 0;
	int found = 0;
	for(int scanned = 0; scanned < TRACE_SCAN_WORDS && p < end && found < TRACE_MAX; scanned++, p++)
	{
		uint32_t value = *p;
		if((value & 1U) && is_code_address(value))
		{
			used += snprintf(line + used, sizeof(line) - used, " 0x%08" PRIx32, value);
			found++;
		}
	}
	if(found > 0)
	{
		LOG_ERR("fault", "  trace%s", line);
	}
}

//frame: hardware-stacked R0, R1, R2, R3, R12, LR, PC, xPSR. For precise faults the stacked PC is
//the faulting instruction; LR is the return address of the function that was running.
void fault_report(uint32_t *frame, uint32_t fault, uint32_t exc_return)
{
	uint32_t cfsr = SCB->CFSR;
	uint32_t hfsr = SCB->HFSR;

	LOG_ERR("fault", "%s CFSR=0x%08lx HFSR=0x%08lx", fault_name[fault], cfsr, hfsr);
	LOG_ERR("fault", "  build=%08lx", hal_build_id());
	log_cfsr_bits(cfsr);
	if(hfsr & HFSR_FORCED)
	{
		LOG_ERR("fault", "  FORCED: escalated to HardFault from a configurable fault (see CFSR bits)");
	}
	if(hfsr & HFSR_VECTTBL)
	{
		LOG_ERR("fault", "  VECTTBL: bus error reading the vector table");
	}
	if(cfsr & CFSR_MMARVALID)
	{
		LOG_ERR("fault", "  MMFAR=0x%08lx", SCB->MMFAR);
	}
	if(cfsr & CFSR_BFARVALID)
	{
		LOG_ERR("fault", "  BFAR=0x%08lx", SCB->BFAR);
	}

	const char *stack = (exc_return & EXC_RETURN_SPSEL) ? "PSP (task)" : "MSP (main/handler)";
	if(stack_region_end((uint32_t)frame) == 0 || stack_region_end((uint32_t)frame) - (uint32_t)frame < 32U)
	{
		LOG_ERR("fault", "  frame %p on %s is outside RAM: stack pointer corrupted", (void *)frame, stack);
		fault_blink_forever(fault);
	}
	LOG_ERR("fault", "  frame %p on %s", (void *)frame, stack);
	LOG_ERR("fault", "  R0=0x%08lx R1=0x%08lx R2=0x%08lx R3=0x%08lx", frame[0], frame[1], frame[2], frame[3]);
	LOG_ERR("fault", "  R12=0x%08lx LR=0x%08lx PC=0x%08lx xPSR=0x%08lx", frame[4], frame[5], frame[6], frame[7]);
	log_stack_trace(frame, exc_return);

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
