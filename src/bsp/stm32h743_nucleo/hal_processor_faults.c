
#include "hal_cpu.h"
#include <stdio.h>
#include "print_colour.h"
#include "cortexm7.h"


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

//2. implement the fault handlers
void HardFault_Handler(void)
{
	printf(BOLD_RED"Exception : Hardfault\n");
	while(1);
}


void MemManage_Handler(void)
{
	printf(BOLD_RED"Exception : MemManage\n");
	//Need to implement these
	while(1);
}

void BusFault_Handler(void)
{
	printf("Exception : BusFault\n");
	//Need to implement these
	while(1);
}

__attribute__ ((naked)) void UsageFault_Handler(void)
{
	//pass the base address of the stack frame saved on exception entry.
	//EXC_RETURN bit 2 tells which stack it is on: 0 = MSP (main, handlers), 1 = PSP (RTOS tasks)
	__asm ("TST LR, #4");
	__asm ("ITE EQ");
	__asm ("MRSEQ r0, MSP");
	__asm ("MRSNE r0, PSP");
	__asm ("B UsageFault_Handler_c");
}

//pBaseStackFrame points at the hardware-stacked frame: R0, R1, R2, R3, R12, LR, PC, xPSR.
//Stacked PC is the faulting instruction; look it up in firmware.list.
//UFSR = upper half of CFSR: bit 0 UNDEFINSTR, bit 1 INVSTATE, bit 9 DIVBYZERO.
void UsageFault_Handler_c(uint32_t *pBaseStackFrame)
{
	uint16_t UFSR = (SCB->CFSR >> 16)& 0xFFFF;
	printf(BOLD_RED"Exception : UsageFault\n");
	printf("UFSR = %u\n",UFSR);
	if(UFSR == 1)
	{
		printf("Undefined instruction UsageFault\n");
	}
	else if(UFSR == 2)
	{
		printf("Invalid state UsageFault\n");
	}
	else if(UFSR == 512)
	{
		printf("Divide by zero UsageFault\n");
	}

	printf("pBaseStackFrame = %p\n",pBaseStackFrame);
	printf("Value of R0 = %lx\n", pBaseStackFrame[0]);
	printf("Value of R1 = %lx\n", pBaseStackFrame[1]);
	printf("Value of R2 = %lx\n", pBaseStackFrame[2]);
	printf("Value of R3 = %lx\n", pBaseStackFrame[3]);
	printf("Value of R12 = %lx\n", pBaseStackFrame[4]);
	printf("Value of LR = %lx\n", pBaseStackFrame[5]);
	printf("Value of PC = %lx\n", pBaseStackFrame[6]);
	printf("Value of XPSR = %lx\n", pBaseStackFrame[7]);
	while(1);
}