#ifndef CORTEX_M7_H
#define CORTEX_M7_H

/*
 * Cortex-M7 core registers, written by hand (not CMSIS): SysTick, SCB (fault status, system
 * handler priorities SHPR, CCR, SHCSR, CPACR), NVIC, core debug (DHCSR, DEMCR), DWT and ITM, and
 * PRIMASK save/restore. Same on every Cortex-M7 chip; the STM32-specific part (IRQ numbers,
 * NVIC_IRQ_PRIORITYn, NO_PR_BITS_IMPLEMENTED) is in stm32h743xx.h.
 * Every register address of the core is defined here; bit meanings used by one file stay there.
 *
 * Docs: PM0253 "Core peripherals" (SCB, SysTick, NVIC registers and bit fields);
 *       ARMv7-M ARM "System Control Space", "Debug" (DHCSR, DEMCR), "DWT", "ITM".
 */

#include <stddef.h>
#include <stdint.h>
#include "reg_bits.h"


/*****************************Base Address of Core Hardware******************************/
#define SCS_BASEADDR        (0xE000E000UL)             /*!< System Control Space Base Address */
#define SYSTICK_BASEADDR    (SCS_BASEADDR +  0x0010UL) /*!< SysTick Base Address */
#define SCB_BASEADDR        (SCS_BASEADDR +  0x0D00UL) /*!< System Control Block Base Address */
#define NVIC_BASEADDR       (SCS_BASEADDR +  0x0100UL) /*!< NVIC Base Address */
#define COREDEBUG_BASEADDR  (SCS_BASEADDR +  0x0DF0UL) /*!< Core debug (DHCSR, DEMCR) Base Address */
#define CPACR_ADDR          (SCS_BASEADDR +  0x0D88UL) /*!< Coprocessor Access Control (FPU on/off) */
#define ITM_BASEADDR        (0xE0000000UL)             /*!< Instrumentation Trace Macrocell */
#define DWT_BASEADDR        (0xE0001000UL)             /*!< Data Watchpoint and Trace (cycle counter) */

//Written to a CoreSight unit's LAR (lock access register) to allow writes to its other registers
#define CORESIGHT_UNLOCK    0xC5ACCE55UL


/*********************Private Peripheral Register Definition Structure********************/

/**
  \brief  Structure type to access the System Timer (SysTick).
 */
typedef struct
{
  __vol uint32_t CSR;                   /*!< Offset: 0x000 (R/W)  SysTick Control and Status Register */
  __vol uint32_t RVR;                   /*!< Offset: 0x004 (R/W)  SysTick Reload Value Register */
  __vol uint32_t VAL;                   /*!< Offset: 0x008 (R/W)  SysTick Current Value Register */
  __vol uint32_t CALIB;                 /*!< Offset: 0x00C (R/ )  SysTick Calibration Register */
} SYSTICK_RegDef_t;

/**
  \brief  Structure type to access the System Control Block (SCB).
 */
typedef struct
{
  __vol uint32_t CPUID;                 //CPUID Base Register                                       	Offset: 0x000 (R/ )
  __vol uint32_t ICSR;                  //Interrupt Control and State Register                      	Offset: 0x004 (R/W)
  __vol uint32_t VTOR;                  //Vector Table Offset Register                              	Offset: 0x008 (R/W)
  __vol uint32_t AIRCR;                 //Application Interrupt and Reset Control Register          	Offset: 0x00C (R/W)
  __vol uint32_t SCR;                   //System Control Register                                   	Offset: 0x010 (R/W)
  __vol uint32_t CCR;                   //Configuration Control Register                            	Offset: 0x014 (R/W)
  __vol uint8_t  SHPR[12U];             //System Handlers Priority Registers (4-7, 8-11, 12-15)     	Offset: 0x018 (R/W)
  __vol uint32_t SHCSR;                 //System Handler Control and State Register                	  Offset: 0x024 (R/W)
  __vol uint32_t CFSR;                  //Configurable Fault Status Register                       	  Offset: 0x028 (R/W)
  __vol uint32_t HFSR;                  //HardFault Status Register                                	  Offset: 0x02C (R/W)
  __vol uint32_t DFSR;                  //Debug Fault Status Register                              	  Offset: 0x030 (R/W)
  __vol uint32_t MMFAR;                 //MemManage Fault Address Register                         	  Offset: 0x034 (R/W)
  __vol uint32_t BFAR;                  //BusFault Address Register                                	  Offset: 0x038 (R/W)
  __vol uint32_t AFSR;                  //Auxiliary Fault Status Register                             Offset: 0x03C (R/W)
} SCB_RegDef_t;

/*
 *  Nested Vectored Interrupt Controller (NVIC) Register Definition Structure
 */
typedef struct
{
    __vol uint32_t ISER[8U];               /*!< Offset: 0x000 (R/W)  Interrupt Set Enable Register */
    __vol uint32_t RESERVED0[24U];
    __vol uint32_t ICER[8U];               /*!< Offset: 0x080 (R/W)  Interrupt Clear Enable Register */
    __vol uint32_t RESERVED1[24U];
    __vol uint32_t ISPR[8U];               /*!< Offset: 0x100 (R/W)  Interrupt Set Pending Register */
    __vol uint32_t RESERVED2[24U];
    __vol uint32_t ICPR[8U];               /*!< Offset: 0x180 (R/W)  Interrupt Clear Pending Register */
    __vol uint32_t RESERVED3[24U];
    __vol uint32_t IABR[8U];               /*!< Offset: 0x200 (R/W)  Interrupt Active bit Register */
    __vol uint32_t RESERVED4[56U];
    __vol uint8_t  IP[240U];               /*!< Offset: 0x300 (R/W)  Interrupt Priority Register (8Bit wide) */
    __vol uint32_t RESERVED5[644U];
    __vol uint32_t STIR;                   /*!< Offset: 0xE00 ( /W)  Software Trigger Interrupt Register */
}  NVIC_RegDef_t;

/*
 *  Core debug registers: DHCSR says whether a debugger is attached, DEMCR powers the trace units
 */
typedef struct
{
    __vol uint32_t DHCSR;                  /*!< Offset: 0x000 (R/W)  Debug Halting Control and Status (bit 0 C_DEBUGEN) */
    __vol uint32_t DCRSR;                  /*!< Offset: 0x004 ( /W)  Debug Core Register Selector */
    __vol uint32_t DCRDR;                  /*!< Offset: 0x008 (R/W)  Debug Core Register Data */
    __vol uint32_t DEMCR;                  /*!< Offset: 0x00C (R/W)  Debug Exception and Monitor Control (bit 24 TRCENA) */
} COREDEBUG_RegDef_t;

/*
 *  ITM: stimulus ports written by software, sent out as trace packets (SWO)
 */
typedef struct
{
    __vol uint32_t STIM[256U];             /*!< Offset: 0x000 (R/W)  Stimulus Ports; read bit 0 = ready for a write */
    __vol uint32_t RESERVED0[640U];
    __vol uint32_t TER;                    /*!< Offset: 0xE00 (R/W)  Trace Enable, one bit per port */
    __vol uint32_t RESERVED1[15U];
    __vol uint32_t TPR;                    /*!< Offset: 0xE40 (R/W)  Trace Privilege */
    __vol uint32_t RESERVED2[15U];
    __vol uint32_t TCR;                    /*!< Offset: 0xE80 (R/W)  Trace Control */
    __vol uint32_t RESERVED3[75U];
    __vol uint32_t LAR;                    /*!< Offset: 0xFB0 ( /W)  Lock Access (CORESIGHT_UNLOCK) */
} ITM_RegDef_t;

/*
 *  DWT: only the cycle counter is used (busy_delay_ms)
 */
typedef struct
{
    __vol uint32_t CTRL;                   /*!< Offset: 0x000 (R/W)  Control (bit 0 CYCCNTENA) */
    __vol uint32_t CYCCNT;                 /*!< Offset: 0x004 (R/W)  Cycle Count, wraps at 2^32 */
    __vol uint32_t RESERVED0[1002U];
    __vol uint32_t LAR;                    /*!< Offset: 0xFB0 ( /W)  Lock Access (CORESIGHT_UNLOCK) */
} DWT_RegDef_t;

//The layouts above against the manual's offsets: a wrong RESERVED size fails the build
_Static_assert(offsetof(SCB_RegDef_t, AFSR) == 0x03C, "SCB layout");
_Static_assert(offsetof(NVIC_RegDef_t, IP) == 0x300, "NVIC layout");
_Static_assert(offsetof(NVIC_RegDef_t, STIR) == 0xE00, "NVIC layout");
_Static_assert(offsetof(COREDEBUG_RegDef_t, DEMCR) == 0x00C, "core debug layout");
_Static_assert(offsetof(ITM_RegDef_t, TER) == 0xE00, "ITM layout");
_Static_assert(offsetof(ITM_RegDef_t, TPR) == 0xE40, "ITM layout");
_Static_assert(offsetof(ITM_RegDef_t, TCR) == 0xE80, "ITM layout");
_Static_assert(offsetof(ITM_RegDef_t, LAR) == 0xFB0, "ITM layout");
_Static_assert(offsetof(DWT_RegDef_t, LAR) == 0xFB0, "DWT layout");


/*****************************Private Peripheral Definition*******************************/

#define SCB                 ((SCB_RegDef_t*)SCB_BASEADDR)           /*!< SCB configuration struct */
#define SYSTICK             ((SYSTICK_RegDef_t*)SYSTICK_BASEADDR)   /*!< SysTick configuration struct */
#define NVIC                ((NVIC_RegDef_t*)NVIC_BASEADDR)         /*!< NVIC configuration struct */
#define COREDEBUG           ((COREDEBUG_RegDef_t*)COREDEBUG_BASEADDR)
#define ITM                 ((ITM_RegDef_t*)ITM_BASEADDR)
#define DWT                 ((DWT_RegDef_t*)DWT_BASEADDR)
#define CPACR               (*(__vol uint32_t *)CPACR_ADDR)


/*****************************Interrupt masking*******************************/

//Interrupts off, returning the old PRIMASK. Unlike disable_interrupt() (hal_cpu.h) it doesn't
//touch the critical section count, so it is safe in handlers and inside a critical section.
static inline uint32_t irq_save(void)
{
    uint32_t primask;
    __asm volatile ("MRS %0, PRIMASK" : "=r"(primask));
    __asm volatile ("cpsid i" : : : "memory");
    return primask;
}

//Puts back the PRIMASK irq_save() returned: interrupts come back on only if they were on before
static inline void irq_restore(uint32_t primask)
{
    __asm volatile ("MSR PRIMASK, %0" : : "r"(primask) : "memory");
}

//Starts the DWT cycle counter (DWT->CYCCNT, one count per CPU clock, wraps at 2^32); calling it
//again does no harm. DEMCR.TRCENA powers the DWT, and on Cortex-M7 the DWT is locked after
//reset, so the key goes to LAR first.
static inline void cycle_counter_start(void)
{
    COREDEBUG->DEMCR |= (1UL << 24);    //TRCENA
    DWT->LAR = CORESIGHT_UNLOCK;
    DWT->CTRL |= (1UL << 0);            //CYCCNTENA
}


#endif // CORTEX_M7_H
