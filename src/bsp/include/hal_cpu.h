#ifndef HALCPU_H
#define HALCPU_H

/*
 * CPU services below the RTOS: critical sections, busy waits, the final stop, and the pieces the
 * custom RTOS scheduler needs from the core. Implemented in src/bsp/h7/hal_cpu.c (Cortex-M7) and
 * src/bsp/pc/hal_cpu.c (stubs).
 *
 * Docs: docs/notes/custom_rtos.md "Critical sections", "Context switch"; PM0253 (PRIMASK, SysTick,
 *       SHPR exception priorities).
 */

#include <stdint.h>

//Critical sections. Nest; interrupts come back on when the outermost one ends.
//No-ops on the PC, where the pthread backend has its own lock.
void disable_interrupt();
void enable_interrupt();
//Current nesting depth of disable_interrupt() (0 outside any critical section)
uint32_t get_interrupt_nesting(void);

void busy_delay_ms(uint32_t ms);

//Stops for good after a fatal error, once the pending log output is out:
//on the board interrupts off and spin (red LED stays on), on the PC exit(1)
void cpu_halt(void) __attribute__((noreturn));

//Used only by the custom RTOS scheduler (src/os/rtos), board only
void init_systick_timer(uint32_t tick_hz);
void init_scheduler_exception_priorities(void);
uint32_t task_stack_init(uint32_t psp_value, void (*task_handler)(void* parameters));

 #endif // HALCPU_H
