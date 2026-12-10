#ifndef HALCPU_H
#define HALCPU_H

#include <stdint.h>

void __disable_irq(void);
void init_systick_timer(uint32_t tick_hz);
void delay_tick(uint32_t tick_delay);
void disable_interrupt();
void enable_interrupt();
void init_scheduler_exception_priorities(void);
void busy_delay_ms(uint32_t ms);
uint32_t task_stack_init(uint32_t psp_value, void (*task_handler)(void* parameters));

 #endif // HALCPU_H