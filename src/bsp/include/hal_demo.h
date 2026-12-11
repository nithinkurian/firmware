#ifndef HAL_DEMO_H
#define HAL_DEMO_H

/*
 * Board experiments for the DEMO=<name> builds (src/common/demo.c picks one). Normal builds don't
 * call them. Implemented in src/bsp/h7/hal_demo.c; src/bsp/pc/hal_demo.c returns false for the
 * board-only ones.
 *
 * Docs: readme.md "Demos" (the list and what to expect); docs/notes/memory_and_startup.md "Faults".
 */

#include <stdbool.h>

//false: the board can't do it (the PC), the demo is skipped.
bool hal_demo_fault_undefined_instruction(void);
bool hal_demo_fault_invalid_state(void);
bool hal_demo_fault_divide_by_zero(void);
//System clock / 8 on MCO2 (PC9, CN8 pin 4) for a scope or logic analyzer
bool hal_demo_mco2_output(void);
//Keeps a value in S16 across a context switch; false when the FPU register changed underneath
bool hal_demo_fpu_check(float value);

#endif // HAL_DEMO_H
