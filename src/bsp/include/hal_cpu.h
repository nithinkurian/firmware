#ifndef HALCPU_H
#define HALCPU_H

/*
 * CPU services below the RTOS: critical sections, busy waits, the final stop, and the pieces the
 * custom RTOS scheduler needs from the core. Implemented in src/bsp/h7/hal_cpu.c (Cortex-M7) and
 * src/bsp/pc/hal_cpu.c (stubs).
 *
 * Docs: src/os/rtos/scheduler.md "Critical sections", "Context switch"; PM0253 (PRIMASK, SysTick,
 *       SHPR exception priorities).
 */

#include <stdint.h>

//Critical sections. Nest; interrupts come back on when the outermost one ends.
//No-ops on the PC, where the pthread backend has its own lock.
void disable_interrupt(void);
void enable_interrupt(void);
//Current nesting depth of disable_interrupt() (0 outside any critical section)
uint32_t get_interrupt_nesting(void);

//Spins for ms without the scheduler (DWT cycle counter on the board, nanosleep on the PC).
//For before run_scheduler() and fault handlers; tasks use rtos_delay_ms, which lets others run.
void busy_delay_ms(uint32_t ms);

//Stops for good after a fatal error, once the pending log output is out:
//on the board interrupts off and spin (red LED stays on), on the PC exit(1)
void cpu_halt(void) __attribute__((noreturn));
//Starts over as from power-on, once the pending log output is out: on the board a system reset
//(the next boot says "software reset"), on the PC the program executes itself again, keeping
//stdin and stdout, so a GUI tab or a pipe carries on
void cpu_reset(void) __attribute__((noreturn));

//Used only by the custom RTOS scheduler (src/os/rtos), board only
//SysTick interrupt tick_hz times a second from SystemCoreClock
void init_systick_timer(uint32_t tick_hz);
//PendSV and SysTick at the lowest priority, so a task switch never interrupts another handler
void init_scheduler_exception_priorities(void);
//CPU clock cycles since the counter started (DWT CYCCNT, extended to 64 bits). Interrupt safe.
//Must be called at least once per 2^32 cycles (10.7 s at 400 MHz) to see every wrap: the
//schedulers call it on every task switch. Per-task CPU use in both board RTOS backends.
uint64_t cpu_cycles(void);
//Builds a new task's first stack frame below psp_value, as if the task had been switched out just
//before task_handler's first instruction. Returns the PSP to store in the TCB.
uint32_t task_stack_init(uint32_t psp_value, void (*task_handler)(void* parameters));

 #endif // HALCPU_H
