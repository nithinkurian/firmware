#ifndef LL_NVIC_H
#define LL_NVIC_H

/*
 * Low-level NVIC helpers: enable, disable and prioritize one interrupt. irq_number is IRQ_NO_*
 * (stm32h743xx.h), the position in the vector table after the 16 system exceptions, not a pin.
 * Like the rest of ll/, no state and no lifecycle: the hal_*.c drivers call these.
 *
 * Docs: PM0253 NVIC (ISER, ICER, IPR); docs/design/drivers.md "Layers".
 */

#include "stm32h743xx.h"

//ISER/ICER are write-1-to-act: a plain write, because reading ICER returns every enabled
//interrupt and a read-modify-write would disable all of them
static inline void ll_nvic_enable(uint8_t irq_number)
{
    NVIC->ISER[irq_number / 32U] = 1U << (irq_number % 32U);
}

static inline void ll_nvic_disable(uint8_t irq_number)
{
    NVIC->ICER[irq_number / 32U] = 1U << (irq_number % 32U);
}

//priority 0 (most urgent) .. 15 (NVIC_IRQ_PRIORITYn). One byte per IRQ; only its top
//NO_PR_BITS_IMPLEMENTED bits exist.
static inline void ll_nvic_set_priority(uint8_t irq_number, uint32_t priority)
{
    NVIC->IP[irq_number] = (uint8_t)((priority & 0xFU) << (8U - NO_PR_BITS_IMPLEMENTED));
}

#endif // LL_NVIC_H
