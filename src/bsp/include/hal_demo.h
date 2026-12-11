#ifndef HAL_DEMO_H
#define HAL_DEMO_H

/*
 * Board experiments for the DEMO=<name> builds (src/app/demo.c picks one); the shell's fault
 * command (src/app/shell.c) calls the three fault ones at run time. Implemented in src/bsp/h7/hal_demo.c; src/bsp/pc/hal_demo.c returns false for the
 * board-only ones.
 *
 * Docs: docs/guides/demos.md (the list and what to expect); docs/design/memory_and_startup.md "Faults".
 */

#include <stdbool.h>

//false: the board can't do it (the PC), the demo is skipped.
//The fault demos don't return on the board: the UsageFault handler prints the report and blinks.
//Jump to an undefined instruction (UNDEFINSTR)
bool hal_demo_fault_undefined_instruction(void);
//Branch to an even address, i.e. ARM state, which Cortex-M doesn't have (INVSTATE)
bool hal_demo_fault_invalid_state(void);
//Integer divide by zero, trapped because enable_processor_faults() sets CCR.DIV_0_TRP (DIVBYZERO)
bool hal_demo_fault_divide_by_zero(void);
//System clock / 8 on MCO2 (PC9, CN8 pin 4) for a scope or logic analyzer
bool hal_demo_mco2_output(void);
//Keeps a value in S16 across a context switch; false when the FPU register changed underneath
bool hal_demo_fpu_check(float value);

#endif // HAL_DEMO_H
