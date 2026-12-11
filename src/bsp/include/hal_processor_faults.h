#ifndef HAL_PROCESSOR_FAULTS_H
#define HAL_PROCESSOR_FAULTS_H

/*
 * CPU fault handling. Implemented in src/bsp/h7/hal_processor_faults.c (handlers and the fault
 * report) and src/bsp/pc/hal_processor_faults.c (nothing).
 *
 * Docs: docs/design/memory_and_startup.md "Faults"; docs/guides/demos.md (DEMO=fault_* builds);
 *       PM0253 "Fault handling" (CFSR, HFSR, MMFAR, BFAR).
 */

//Enables the separate MemManage, BusFault and UsageFault handlers (otherwise every fault is a
//HardFault) and divide-by-zero trapping. Each handler prints a fault report and blinks the red LED.
//The pc version does nothing: the host OS reports crashes.
void enable_processor_faults(void);

#endif // HAL_PROCESSOR_FAULTS_H
