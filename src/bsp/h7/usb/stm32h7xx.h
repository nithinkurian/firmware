#ifndef STM32H7XX_H
#define STM32H7XX_H

/*
 * Minimal CMSIS/Cube-shaped shim so TinyUSB's dwc2_stm32.h builds without ST's HAL package.
 * Only what portable/synopsys/dwc2 needs for OPT_MCU_STM32H7 full-speed OTG.
 */
#include "stm32h743xx.h"
#include <stdint.h>

#ifndef __NOP
#define __NOP() __asm volatile ("nop")
#endif

typedef int32_t IRQn_Type;

extern uint32_t SystemCoreClock;

#define USB2_OTG_FS			1
#define USB_OTG_FS_PERIPH_BASE		USB2_OTG_FS_BASEADDR
#define OTG_FS_IRQn			((IRQn_Type)IRQ_NO_OTG_FS)

/* AHB1ENR / AHB1LPENR USB2 FS (RM0433) */
#define RCC_AHB1ENR_USB2OTGFSEN		(1U << 27)
#define RCC_AHB1LPENR_USB2OTGFSULPILPEN	(1U << 27)

static inline void NVIC_EnableIRQ(IRQn_Type irq)
{
	nvic_enable_irq((uint8_t)irq);
}

static inline void NVIC_DisableIRQ(IRQn_Type irq)
{
	nvic_disable_irq((uint8_t)irq);
}

#endif /* STM32H7XX_H */
