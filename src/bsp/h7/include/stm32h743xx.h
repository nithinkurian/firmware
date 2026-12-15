#ifndef STM32H743XX_H
#define STM32H743XX_H

/*
 * The STM32H743 device, written by hand from the reference manual (not ST's CMSIS header):
 * memory and peripheral base addresses, register layout structs (GPIO_RegDef_t, RCC_RegDef_t,
 * USART_RegDef_t, PWR, FLASH, the debug and trace units...), peripheral pointers (GPIOA, RCC,
 * USART3...), clock enable/disable and reset macros, and IRQ numbers. Core (Cortex-M7) registers
 * are in cortexm7.h. Every register address of the chip is defined here; bit meanings used by one
 * file stay in that file.
 * Only what this firmware uses is complete; check a register against RM0433 before relying on
 * one that nothing uses yet.
 *
 * Docs: RM0433 "Memory map and register boundary addresses" (base addresses), each peripheral's
 *       "register map" table (struct layouts), RCC chapter (ENR/RSTR bits), "NVIC" vector table
 *       (IRQ numbers).
 */

#include "cortexm7.h"

/********************Base Address of Flash and SRAM memories*********************/
#define FLASH_BASEADDR              0x08000000U //LENGTH = 2048K End 0x0820 0000
#define SYSTEM_MEM_BASEADDR         0x1FF00000U //LENGTH = 128K  End 0x1FF2 0000
#define DTCMRAM_BASEADDR            0x20000000U //LENGTH = 128K  End 0x2002 0000
#define SRAM_BASEADDR               0x24000000U //LENGTH = 512K  End 0x2408 0000
#define SRAM123_BASEADDR            0x30000000U //LENGTH = 288K  End 0x3004 8000
#define SRAM4_BASEADDR              0x38000000U //LENGTH = 64K   End 0x3801 0000

/*************Base Address of AHBx and APBx Bus Peripheral Addresses**************/
#define PERIPH_BASEADDR             0x40000000U
#define APB1_PERIPH_BASEADDR        PERIPH_BASEADDR
#define APB2_PERIPH_BASEADDR        0x40010000U
#define AHB1_PERIPH_BASEADDR        0x40020000U
#define AHB2_PERIPH_BASEADDR        0x48020000U
#define APB3_PERIPH_BASEADDR        0x50000000U
#define AHB3_PERIPH_BASEADDR        0x51000000U
#define APB4_PERIPH_BASEADDR        0x58000000U
#define AHB4_PERIPH_BASEADDR        0x58020000U

/***************************Base Address of Peripherals***************************/
/*
 *  Base Address of Peripheral in APB1 Bus 0x40000000U
 */
#define SPI2_I2S2_BASEADDR          (APB1_PERIPH_BASEADDR + 0x3800U)
#define SPI3_I2S3_BASEADDR          (APB1_PERIPH_BASEADDR + 0x3C00U)
#define USART2_BASEADDR             (APB1_PERIPH_BASEADDR + 0x4400U)
#define USART3_BASEADDR             (APB1_PERIPH_BASEADDR + 0x4800U)
#define UART4_BASEADDR              (APB1_PERIPH_BASEADDR + 0x4C00U)
#define UART5_BASEADDR              (APB1_PERIPH_BASEADDR + 0x5000U)
#define I2C1_BASEADDR               (APB1_PERIPH_BASEADDR + 0x5400U)
#define I2C2_BASEADDR               (APB1_PERIPH_BASEADDR + 0x5800U)
#define I2C3_BASEADDR               (APB1_PERIPH_BASEADDR + 0x5C00U)
#define UART7_BASEADDR              (APB1_PERIPH_BASEADDR + 0x7800U)
#define UART8_BASEADDR              (APB1_PERIPH_BASEADDR + 0x7C00U)
                                    
/*                                  
 *  Base Address of Peripheral in APB2 Bus 0x40010000U
 */
#define USART1_BASEADDR             (APB2_PERIPH_BASEADDR + 0x1000U)
#define USART6_BASEADDR             (APB2_PERIPH_BASEADDR + 0x1400U)
#define SPI1_I2S1_BASEADDR          (APB2_PERIPH_BASEADDR + 0x3000U)
#define SPI4_BASEADDR               (APB2_PERIPH_BASEADDR + 0x3400U)
#define SPI5_BASEADDR               (APB2_PERIPH_BASEADDR + 0x5000U)

/*
 *  Base Address of Peripheral in AHB1 Bus 0x40020000U
 */
#define DMA1_BASEADDR               (AHB1_PERIPH_BASEADDR + 0x0000U)
#define DMA2_BASEADDR               (AHB1_PERIPH_BASEADDR + 0x0400U)
#define DMAMUX1_BASEADDR            (AHB1_PERIPH_BASEADDR + 0x0800U)
#define ADC1_ADC2_BASEADDR          (AHB1_PERIPH_BASEADDR + 0x2000U)
#define USB1_OTG_HS_BASEADDR        (AHB1_PERIPH_BASEADDR +0x20000U)
#define USB2_OTG_FS_BASEADDR        (AHB1_PERIPH_BASEADDR +0x60000U)


/*
 *  Base Address of Peripheral in AHB2 Bus 0x48020000U
 */

/*
 *  Base Address of Peripheral in APB3 Bus 0x50000000U
 */

/*
 *  Base Address of Peripheral in AHB3 Bus 0x51000000U
 */


/*
 *  Base Address of Peripheral in APB4 Bus 0x58000000U
 */
#define EXTI_BASEADDR               (APB4_PERIPH_BASEADDR + 0x0000U)
#define SYSCFG_BASEADDR             (APB4_PERIPH_BASEADDR + 0x0400U)
#define LPUART1_BASEADDR            (APB4_PERIPH_BASEADDR + 0x0C00U)
#define SPI6_BASEADDR               (APB4_PERIPH_BASEADDR + 0x1400U)
#define I2C4_BASEADDR               (APB4_PERIPH_BASEADDR + 0x1C00U)
#define IWDG1_BASEADDR              (APB4_PERIPH_BASEADDR + 0x4800U)	//independent watchdog

/*
 *  Base Address of Peripheral in AHB4 Bus 0x58020000U
 */
#define GPIOA_BASEADDR              (AHB4_PERIPH_BASEADDR +0x0000U)
#define GPIOB_BASEADDR              (AHB4_PERIPH_BASEADDR +0x0400U)
#define GPIOC_BASEADDR              (AHB4_PERIPH_BASEADDR +0x0800U)
#define GPIOD_BASEADDR              (AHB4_PERIPH_BASEADDR +0x0C00U)
#define GPIOE_BASEADDR              (AHB4_PERIPH_BASEADDR +0x1000U)
#define GPIOF_BASEADDR              (AHB4_PERIPH_BASEADDR +0x1400U)
#define GPIOG_BASEADDR              (AHB4_PERIPH_BASEADDR +0x1800U)
#define GPIOH_BASEADDR              (AHB4_PERIPH_BASEADDR +0x1C00U)
#define GPIOI_BASEADDR              (AHB4_PERIPH_BASEADDR +0x2000U)
#define GPIOJ_BASEADDR              (AHB4_PERIPH_BASEADDR +0x2400U)
#define GPIOK_BASEADDR              (AHB4_PERIPH_BASEADDR +0x2800U)
#define RCC_BASEADDR                (AHB4_PERIPH_BASEADDR +0x4400U)
#define PWR_BASEADDR                (AHB4_PERIPH_BASEADDR +0x4800U)
#define ADC3_BASEADDR               (AHB4_PERIPH_BASEADDR +0x6000U)

/*
 *  Base Address of Peripheral in AHB3 Bus 0x51000000U (flash interface, FMC, AXI interconnect)
 */
#define AXI_GPV_BASEADDR            (AHB3_PERIPH_BASEADDR + 0x0000U)
#define FLASH_IF_BASEADDR           (0x52002000U)   //flash interface registers (FLASH_ACR...)
#define FMC_BASEADDR                (0x52004000U)

/*
 *  Debug and trace components on the system bus (CPU view)
 */
#define DBGMCU_BASEADDR             (0x5C001000U)
#define SWO_BASEADDR                (0x5C003000U)   //asynchronous trace output (the SWO pin)
#define SWTF_BASEADDR               (0x5C004000U)   //trace funnel in front of the SWO unit


/*********************Peripheral Register Definition Structure********************/

/*
 *  GPIO peripheral Register Definition Structure
 */
typedef struct
{
    __vol uint32_t MODER;     //GPIO port mode register               Offset 0x00
    __vol uint32_t OTYPE;    //GPIO port output type register        Offset 0x04
    __vol uint32_t OSPEEDR;   //GPIO port output speed register       Offset 0x08
    __vol uint32_t PUPDR;     //GPIO port pull-up/pull-down register  Offset 0x0C
    __vol uint32_t IDR;       //GPIO port input data register         Offset 0x10
    __vol uint32_t ODR;       //GPIO port output data register        Offset 0x14
    __vol uint32_t BSRR;      //GPIO port bit set/reset register      Offset 0x18
    __vol uint32_t LCKR;      //GPIO port configuration lock register Offset 0x1C
    __vol uint32_t AFR[2];    //GPIO alternate function register      Offset 0x20
}GPIO_RegDef_t;

/*
 *  RCC peripheral Register Definition Structure
 */
typedef struct
{
    __vol uint32_t CR;              //Offset 0x00
    __vol uint32_t ICSCR;           //Offset 0x04
    __vol uint32_t CRRCR;           //Offset 0x08
    __vol uint32_t CSICFGR;         //Offset 0x0C
    __vol uint32_t CFGR;            //Offset 0x10
    __vol uint32_t RESERVED1;       //Offset 0x14
    __vol uint32_t D1CFGR;          //Offset 0x18
    __vol uint32_t D2CFGR;          //Offset 0x1C
    __vol uint32_t D3CFGR;          //Offset 0x20
    __vol uint32_t RESERVED2;       //Offset 0x24
    __vol uint32_t PLLCKSELR;       //Offset 0x28
    __vol uint32_t PLLCFGR;         //Offset 0x2c
    __vol uint32_t PLL1DIVR;        //Offset 0x30
    __vol uint32_t PLL1FRACR;       //Offset 0x34
    __vol uint32_t PLL2DIVR;        //Offset 0x38
    __vol uint32_t PLL2FRACR;       //Offset 0x3c
    __vol uint32_t PLL3DIVR;        //Offset 0x40
    __vol uint32_t PLL3FRACR;       //Offset 0x44
    __vol uint32_t RESERVED3;       //Offset 0x48
    __vol uint32_t D1CCIPR;         //Offset 0x4c
    __vol uint32_t D2CCIP1R;        //Offset 0x50
    __vol uint32_t D2CCIP2R;        //Offset 0x54
    __vol uint32_t D3CCIPR;         //Offset 0x58
    __vol uint32_t RESERVED4;       //Offset 0x5c
    __vol uint32_t CIER;            //Offset 0x60
    __vol uint32_t CIFR;            //Offset 0x64
    __vol uint32_t CICR;            //Offset 0x68
    __vol uint32_t RESERVED5;       //Offset 0x6c
    __vol uint32_t BDCR;            //Offset 0x70
    __vol uint32_t CSR;             //Offset 0x74
    __vol uint32_t RESERVED6;       //Offset 0x78
    __vol uint32_t AHB3RSTR;        //Offset 0x7c
    __vol uint32_t AHB1RSTR;        //Offset 0x80
    __vol uint32_t AHB2RSTR;        //Offset 0x84
    __vol uint32_t AHB4RSTR;        //Offset 0x88
    __vol uint32_t APB3RSTR;        //Offset 0x8c
    __vol uint32_t APB1LRSTR;       //Offset 0x90
    __vol uint32_t APB1HRSTR;       //Offset 0x94
    __vol uint32_t APB2RSTR;        //Offset 0x98
    __vol uint32_t APB4RSTR;        //Offset 0x9c
    __vol uint32_t GCR;             //Offset 0xA0
    __vol uint32_t RESERVED7;       //Offset 0xA4
    __vol uint32_t D3AMR;           //Offset 0xA8
    __vol uint32_t RESERVED8[9];    //Offset 0xAc
    __vol uint32_t RSR;             //Offset 0xD0
    __vol uint32_t AHB3ENR;         //Offset 0xD4
    __vol uint32_t AHB1ENR;         //Offset 0xD8
    __vol uint32_t AHB2ENR;         //Offset 0xDc
    __vol uint32_t AHB4ENR;         //Offset 0xE0
    __vol uint32_t APB3ENR;         //Offset 0xE4
    __vol uint32_t APB1LENR;        //Offset 0xE8
    __vol uint32_t APB1HENR;        //Offset 0xEc
    __vol uint32_t APB2ENR;         //Offset 0xF0
    __vol uint32_t APB4ENR;         //Offset 0xF4
    __vol uint32_t RESERVED9;       //Offset 0xF8
    __vol uint32_t AHB3LPENR;       //Offset 0xFc
    __vol uint32_t AHB1LPENR;       //Offset 0x100
    __vol uint32_t AHB2LPENR;       //Offset 0x104
    __vol uint32_t AHB4LPENR;       //Offset 0x108
    __vol uint32_t APB3LPENR;       //Offset 0x10c
    __vol uint32_t APB1LLPENR;      //Offset 0x110
    __vol uint32_t APB1HLPENR;      //Offset 0x114
    __vol uint32_t APB2LPENR;       //Offset 0x118
    __vol uint32_t APB4LPENR;       //Offset 0x11c
    __vol uint32_t RESERVED10[5];   //Offset 0x120
    __vol uint32_t C1_AHB3ENR;      //Offset 0x134
    __vol uint32_t C1_AHB1ENR;      //Offset 0x138
    __vol uint32_t C1_AHB2ENR;      //Offset 0x13c
    __vol uint32_t C1_AHB4ENR;      //Offset 0x140
    __vol uint32_t C1_APB3ENR;      //Offset 0x144
    __vol uint32_t C1_APB1LENR;     //Offset 0x148
    __vol uint32_t C1_APB1HENR;     //Offset 0x14c
    __vol uint32_t C1_APB2ENR;      //Offset 0x150
    __vol uint32_t C1_APB4ENR;      //Offset 0x154
    __vol uint32_t RESERVED11;      //Offset 0x158
    __vol uint32_t C1_AHB3LPENR;    //Offset 0x15c
    __vol uint32_t C1_AHB1LPENR;    //Offset 0x160
    __vol uint32_t C1_AHB2LPENR;    //Offset 0x164
    __vol uint32_t C1_AHB4LPENR;    //Offset 0x168
    __vol uint32_t C1_APB3LPENR;    //Offset 0x16c
    __vol uint32_t C1_APB1LLPENR;   //Offset 0x170
    __vol uint32_t C1_APB1HLPENR;   //Offset 0x174
    __vol uint32_t C1_APB2LPENR;    //Offset 0x178
    __vol uint32_t C1_APB4LPENR;    //Offset 0x17c
}RCC_RegDef_t;

/*
 *  EXTI peripheral Register Definition Structure
 */
typedef struct
{
    __vol uint32_t RTSR1;           //Offset 0x00
    __vol uint32_t FTSR1;           //Offset 0x04
    __vol uint32_t SWIER1;          //Offset 0x08
    __vol uint32_t D3PMR1;          //Offset 0x0C
    __vol uint32_t D3PCR1L;         //Offset 0x10
    __vol uint32_t D3PCR1H;         //Offset 0x14
    __vol uint32_t RESERVED1[2];    //Offset 0x18 - 0x1C
    __vol uint32_t RTSR2;           //Offset 0x20
    __vol uint32_t FTSR2;           //Offset 0x24
    __vol uint32_t SWIER2;          //Offset 0x28
    __vol uint32_t D3PMR2;          //Offset 0x2c
    __vol uint32_t D3PCR2L;         //Offset 0x30
    __vol uint32_t D3PCR2H;         //Offset 0x34
    __vol uint32_t RESERVED2[2];    //Offset 0x38 - 0x3c
    __vol uint32_t RTSR3;           //Offset 0x40
    __vol uint32_t FTSR3;           //Offset 0x44
    __vol uint32_t SWIER3;          //Offset 0x48
    __vol uint32_t D3PMR3;          //Offset 0x4c
    __vol uint32_t D3PCR3L;         //Offset 0x50
    __vol uint32_t D3PCR3H;         //Offset 0x54
    __vol uint32_t RESERVED3[10];   //Offset 0x58 - 0x7c
    __vol uint32_t CPUIMR1;         //Offset 0x80
    __vol uint32_t CPUEMR1;         //Offset 0x84
    __vol uint32_t CPUPR1;          //Offset 0x88
    __vol uint32_t RESERVED4;       //Offset 0x8c
    __vol uint32_t CPUIMR2;         //Offset 0x90
    __vol uint32_t CPUEMR2;         //Offset 0x94
    __vol uint32_t CPUPR2;          //Offset 0x98
    __vol uint32_t RESERVED5;       //Offset 0x9c
    __vol uint32_t CPUIMR3;         //Offset 0xA0
    __vol uint32_t CPUEMR3;         //Offset 0xA4
    __vol uint32_t CPUPR3;          //Offset 0xA8
}EXTI_RegDef_t;

/*
 *  System configuration controller Register Definition Structure
 */
typedef struct
{
    __vol uint32_t RESERVED1;      /*!< Reserved,                                           Address offset: 0x00        */
    __vol uint32_t PMCR;           /*!< SYSCFG peripheral mode configuration register,      Address offset: 0x04        */
    __vol uint32_t EXTICR[4];      /*!< SYSCFG external interrupt configuration registers,  Address offset: 0x08-0x14   */
    __vol uint32_t CFGR;           /*!< SYSCFG configuration registers,                     Address offset: 0x18        */
    __vol uint32_t RESERVED2;      /*!< Reserved,                                           Address offset: 0x1C        */
    __vol uint32_t CCCSR;          /*!< SYSCFG compensation cell control/status register,   Address offset: 0x20        */
    __vol uint32_t CCVR;           /*!< SYSCFG compensation cell value register,            Address offset: 0x24        */
    __vol uint32_t CCCR;           /*!< SYSCFG compensation cell code register,             Address offset: 0x28        */
    __vol uint32_t PWRCR;          /*!< PWR control register,                               Address offset: 0x2C        */
    __vol uint32_t RESERVED3[61];  /*!< Reserved, 0x30-0x120                                                            */
    __vol uint32_t PKGR;           /*!< SYSCFG package register,                            Address offset: 0x124       */
    __vol uint32_t RESERVED4[118]; /*!< Reserved, 0x128-0x2FC                                                           */
    __vol uint32_t UR0;            /*!< SYSCFG user register 0,                             Address offset: 0x300       */
    __vol uint32_t UR1;            /*!< SYSCFG user register 1,                             Address offset: 0x304       */
    __vol uint32_t UR2;            /*!< SYSCFG user register 2,                             Address offset: 0x308       */
    __vol uint32_t UR3;            /*!< SYSCFG user register 3,                             Address offset: 0x30C       */
    __vol uint32_t UR4;            /*!< SYSCFG user register 4,                             Address offset: 0x310       */
    __vol uint32_t UR5;            /*!< SYSCFG user register 5,                             Address offset: 0x314       */
    __vol uint32_t UR6;            /*!< SYSCFG user register 6,                             Address offset: 0x318       */
    __vol uint32_t UR7;            /*!< SYSCFG user register 7,                             Address offset: 0x31C       */
    __vol uint32_t UR8;            /*!< SYSCFG user register 8,                             Address offset: 0x320       */
    __vol uint32_t UR9;            /*!< SYSCFG user register 9,                             Address offset: 0x324       */
    __vol uint32_t UR10;           /*!< SYSCFG user register 10,                            Address offset: 0x328       */
    __vol uint32_t UR11;           /*!< SYSCFG user register 11,                            Address offset: 0x32C       */
    __vol uint32_t UR12;           /*!< SYSCFG user register 12,                            Address offset: 0x330       */
    __vol uint32_t UR13;           /*!< SYSCFG user register 13,                            Address offset: 0x334       */
    __vol uint32_t UR14;           /*!< SYSCFG user register 14,                            Address offset: 0x338       */
    __vol uint32_t UR15;           /*!< SYSCFG user register 15,                            Address offset: 0x33C       */
    __vol uint32_t UR16;           /*!< SYSCFG user register 16,                            Address offset: 0x340       */
    __vol uint32_t UR17;           /*!< SYSCFG user register 17,                            Address offset: 0x344       */

} SYSCFG_RegDef_t;

/*
 *  USART/UART peripheral Register Definition Structure (same layout for USART1..UART8)
 */
typedef struct
{
    __vol uint32_t CR1;           /* Address offset: 0x00        */
    __vol uint32_t CR2;           /* Address offset: 0x04        */
    __vol uint32_t CR3;           /* Address offset: 0x08        */
    __vol uint32_t BRR;           /* Address offset: 0x0C        */
    __vol uint32_t GTPR;          /* Address offset: 0x10        */
    __vol uint32_t RTOR;          /* Address offset: 0x14        */
    __vol uint32_t RQR;           /* Address offset: 0x18        */
    __vol uint32_t ISR;           /* Address offset: 0x1C        */
    __vol uint32_t ICR;           /* Address offset: 0x20        */
    __vol uint32_t RDR;           /* Address offset: 0x24        */
    __vol uint32_t TDR;           /* Address offset: 0x28        */
    __vol uint32_t PRESCALE;      /* Address offset: 0x2C        */

} USART_RegDef_t;

/*
 *  DMA1/DMA2: 8 streams each. A stream copies NDTR items between a peripheral register (PAR)
 *  and memory (M0AR), one item per request from the peripheral. LISR/HISR hold the flags of
 *  streams 0-3/4-7, LIFCR/HIFCR clear them (dma_stream.h has the bit positions).
 */
typedef struct
{
    __vol uint32_t CR;            /* Address offset: 0x00 + 0x18 * x  configuration, EN */
    __vol uint32_t NDTR;          /* Address offset: 0x04 + 0x18 * x  items left to transfer */
    __vol uint32_t PAR;           /* Address offset: 0x08 + 0x18 * x  peripheral address */
    __vol uint32_t M0AR;          /* Address offset: 0x0C + 0x18 * x  memory address */
    __vol uint32_t M1AR;          /* Address offset: 0x10 + 0x18 * x  second buffer (double-buffer mode) */
    __vol uint32_t FCR;           /* Address offset: 0x14 + 0x18 * x  FIFO / direct mode */
} DMA_Stream_RegDef_t;

typedef struct
{
    __vol uint32_t LISR;          /* Address offset: 0x00  flags of streams 0-3 */
    __vol uint32_t HISR;          /* Address offset: 0x04  flags of streams 4-7 */
    __vol uint32_t LIFCR;         /* Address offset: 0x08  write 1 to clear a LISR flag */
    __vol uint32_t HIFCR;         /* Address offset: 0x0C  write 1 to clear a HISR flag */
    DMA_Stream_RegDef_t S[8];     /* Address offset: 0x10 */
} DMA_RegDef_t;

/*
 *  DMAMUX1: which peripheral request drives which stream. Channels 0-7 feed DMA1 streams 0-7,
 *  channels 8-15 DMA2 streams 0-7; CCR[x] bits 6:0 are the request number (RM0433 "DMAMUX1
 *  mapping", e.g. 46 = usart3_tx_dma).
 */
typedef struct
{
    __vol uint32_t CCR[16];       /* Address offset: 0x00 + 0x04 * x */
} DMAMUX_RegDef_t;

/*
 *  PWR: power supply and core voltage scaling (only the registers up to D3CR)
 */
typedef struct
{
    __vol uint32_t CR1;           /* Address offset: 0x00        */
    __vol uint32_t CSR1;          /* Address offset: 0x04        */
    __vol uint32_t CR2;           /* Address offset: 0x08        */
    __vol uint32_t CR3;           /* Address offset: 0x0C  supply configuration */
    __vol uint32_t CPUCR;         /* Address offset: 0x10        */
    __vol uint32_t RESERVED1;     /* Address offset: 0x14        */
    __vol uint32_t D3CR;          /* Address offset: 0x18  voltage scaling (VOS) */
} PWR_RegDef_t;

/*
 *  Flash interface: only ACR (read latency) is used
 */
typedef struct
{
    __vol uint32_t ACR;           /* Address offset: 0x00        */
} FLASH_RegDef_t;

/*
 *  DBGMCU: device ID, debug/trace clocks, and which peripherals freeze when the core is halted
 */
typedef struct
{
    __vol uint32_t IDCODE;        /* Address offset: 0x00  revision (bits 31:16) and device ID */
    __vol uint32_t CR;            /* Address offset: 0x04  TRACECLKEN, D1DBGCKEN, D3DBGCKEN... */
    uint32_t RESERVED0[11];       /* 0x08-0x30 */
    __vol uint32_t APB3FZ1;       /* 0x34 */
    uint32_t RESERVED1[1];        /* 0x38 */
    __vol uint32_t APB1FZ1;       /* 0x3C */
    __vol uint32_t APB1FZ2;       /* 0x40 */
    uint32_t RESERVED2[2];        /* 0x44-0x48 */
    __vol uint32_t APB2FZ1;       /* 0x4C */
    uint32_t RESERVED3[1];        /* 0x50 */
    __vol uint32_t APB4FZ1;       /* 0x54  bit 18 = DBG_IWDG1: freeze IWDG1 while halted */
} DBGMCU_RegDef_t;

/*
 *  IWDG1: independent watchdog, clocked by LSI (~32 kHz). Once started it only stops on a reset.
 */
typedef struct
{
    __vol uint32_t KR;            /* 0x00  key: 0x5555 write access, 0xCCCC start, 0xAAAA reload */
    __vol uint32_t PR;            /* 0x04  prescaler 0..6 -> /4../256 (write only after 0x5555) */
    __vol uint32_t RLR;           /* 0x08  reload 0..0xFFF; timeout = (RLR+1) * divider / LSI */
    __vol uint32_t SR;            /* 0x0C  PVU/RVU: wait until 0 after writing PR/RLR */
    __vol uint32_t WINR;          /* 0x10  window (unused here) */
} IWDG_RegDef_t;

/*
 *  SWO unit: pin protocol and prescaler of the SWO pin (a CoreSight unit, locked after reset)
 */
typedef struct
{
    __vol uint32_t RESERVED0[4];  /* Address offset: 0x000-0x00C */
    __vol uint32_t CODR;          /* Address offset: 0x010  prescaler: pin rate = trace clock / (CODR + 1) */
    __vol uint32_t RESERVED1[55]; /* Address offset: 0x014-0x0EC */
    __vol uint32_t SPPR;          /* Address offset: 0x0F0  pin protocol: 1 Manchester, 2 NRZ (UART) */
    __vol uint32_t RESERVED2[943];/* Address offset: 0x0F4-0xFAC */
    __vol uint32_t LAR;           /* Address offset: 0xFB0  lock access (CORESIGHT_UNLOCK) */
} SWO_RegDef_t;

/*
 *  SWTF: trace funnel, one enable bit per source (slave port 0 = Cortex-M7)
 */
typedef struct
{
    __vol uint32_t CTRL;          /* Address offset: 0x000       */
    __vol uint32_t RESERVED0[1003];/* Address offset: 0x004-0xFAC */
    __vol uint32_t LAR;           /* Address offset: 0xFB0  lock access (CORESIGHT_UNLOCK) */
} SWTF_RegDef_t;

_Static_assert(offsetof(RCC_RegDef_t, RSR) == 0xD0, "RCC layout");
_Static_assert(offsetof(RCC_RegDef_t, C1_APB4LPENR) == 0x17C, "RCC layout");
_Static_assert(offsetof(EXTI_RegDef_t, CPUPR1) == 0x88, "EXTI layout");
_Static_assert(offsetof(SYSCFG_RegDef_t, UR17) == 0x344, "SYSCFG layout");
_Static_assert(offsetof(USART_RegDef_t, PRESCALE) == 0x2C, "USART layout");
_Static_assert(offsetof(PWR_RegDef_t, D3CR) == 0x18, "PWR layout");
_Static_assert(offsetof(DMA_RegDef_t, S[0].CR) == 0x10, "DMA layout");
_Static_assert(offsetof(DMA_RegDef_t, S[7].FCR) == 0x10 + 0x18 * 7 + 0x14, "DMA layout");
_Static_assert(offsetof(SWO_RegDef_t, CODR) == 0x010, "SWO layout");
_Static_assert(offsetof(SWO_RegDef_t, SPPR) == 0x0F0, "SWO layout");
_Static_assert(offsetof(SWO_RegDef_t, LAR) == 0xFB0, "SWO layout");
_Static_assert(offsetof(SWTF_RegDef_t, LAR) == 0xFB0, "SWTF layout");
_Static_assert(offsetof(DBGMCU_RegDef_t, APB4FZ1) == 0x54, "DBGMCU layout");
_Static_assert(offsetof(IWDG_RegDef_t, WINR) == 0x10, "IWDG layout");


/*****************************Peripheral Definition*******************************/
//Each peripheral as a pointer to its register struct: GPIOD->ODR, RCC->AHB4ENR...
#define GPIOA                       ((GPIO_RegDef_t*)GPIOA_BASEADDR)
#define GPIOB                       ((GPIO_RegDef_t*)GPIOB_BASEADDR)
#define GPIOC                       ((GPIO_RegDef_t*)GPIOC_BASEADDR)
#define GPIOD                       ((GPIO_RegDef_t*)GPIOD_BASEADDR)
#define GPIOE                       ((GPIO_RegDef_t*)GPIOE_BASEADDR)
#define GPIOF                       ((GPIO_RegDef_t*)GPIOF_BASEADDR)
#define GPIOG                       ((GPIO_RegDef_t*)GPIOG_BASEADDR)
#define GPIOH                       ((GPIO_RegDef_t*)GPIOH_BASEADDR)
#define GPIOI                       ((GPIO_RegDef_t*)GPIOI_BASEADDR)
#define GPIOJ                       ((GPIO_RegDef_t*)GPIOJ_BASEADDR)
#define GPIOK                       ((GPIO_RegDef_t*)GPIOK_BASEADDR)

#define RCC                         ((RCC_RegDef_t*)RCC_BASEADDR)
#define PWR                         ((PWR_RegDef_t*)PWR_BASEADDR)
#define FLASH_IF                    ((FLASH_RegDef_t*)FLASH_IF_BASEADDR)
#define DBGMCU                      ((DBGMCU_RegDef_t*)DBGMCU_BASEADDR)
#define IWDG1                       ((IWDG_RegDef_t*)IWDG1_BASEADDR)
#define SWO                         ((SWO_RegDef_t*)SWO_BASEADDR)
#define SWTF                        ((SWTF_RegDef_t*)SWTF_BASEADDR)
//Single registers SystemInit writes once (RM0433 FMC chapter BCR1; AXI interconnect TARG7 FN_MOD)
#define FMC_BCR1                    (*(__vol uint32_t *)(FMC_BASEADDR + 0x000U))
#define AXI_TARG7_FN_MOD            (*(__vol uint32_t *)(AXI_GPV_BASEADDR + 0x8108U))
#define EXTI                        ((EXTI_RegDef_t*)EXTI_BASEADDR)
#define SYSCFG                      ((SYSCFG_RegDef_t*)SYSCFG_BASEADDR)

#define DMA1                        ((DMA_RegDef_t*)DMA1_BASEADDR)
#define DMA2                        ((DMA_RegDef_t*)DMA2_BASEADDR)
#define DMAMUX1                     ((DMAMUX_RegDef_t*)DMAMUX1_BASEADDR)

#define USART1                      ((USART_RegDef_t*)USART1_BASEADDR)
#define USART2                      ((USART_RegDef_t*)USART2_BASEADDR)
#define USART3                      ((USART_RegDef_t*)USART3_BASEADDR)
#define UART4                       ((USART_RegDef_t*)UART4_BASEADDR)
#define UART5                       ((USART_RegDef_t*)UART5_BASEADDR)
#define USART6                      ((USART_RegDef_t*)USART6_BASEADDR)
#define UART7                       ((USART_RegDef_t*)UART7_BASEADDR)
#define UART8                       ((USART_RegDef_t*)UART8_BASEADDR)




/**********************Clock Enable Macros for Peripherals************************/
//Set the peripheral's RCC enable bit. A peripheral ignores register writes while its clock is off.
//GPIO ports are enabled by gpio_pins.c from the port index, USART3 by drv/hal_usart.c.
#define SYSCFG_PERI_CLK_EN()         SET_BIT(RCC->APB4ENR,1)

/*******************************MISC MACROS*********************************/
#define HSI_CLK                 64000000U   //internal 64 MHz RC oscillator, the clock after reset
//NVIC priority fields are 8 bits but only the top 4 exist: priority n is written as n << (8 - 4)
#define NO_PR_BITS_IMPLEMENTED  4


/*
 *  Port index from a GPIOx pointer: GPIOA 0 .. GPIOK 10. The ports are 0x400 apart, and the index
 *  is both the port's RCC_AHB4ENR/AHB4RSTR bit and the value SYSCFG_EXTICR takes for that port.
 */
#define GPIO_PORT_INDEX(x)          ((uint32_t)(((uint32_t)(x) - GPIOA_BASEADDR) / 0x400U))
//The other way: GPIOx from a port index 0..10
#define GPIO_PORT(index)            ((GPIO_RegDef_t*)(GPIOA_BASEADDR + (0x400U * (uint32_t)(index))))

/*
 *  IRQ (Interrupt Request) Numbers: position in the vector table after the 16 Cortex-M system
 *  exceptions, i.e. the NVIC bit number. EXTI lines 0-4 have one interrupt each; lines 5-9 and
 *  10-15 share one, so their handler must check EXTI pending bits to see which pin fired.
 */

#define IRQ_NO_EXTI0                6
#define IRQ_NO_EXTI1                7
#define IRQ_NO_EXTI2                8
#define IRQ_NO_EXTI3                9
#define IRQ_NO_EXTI4                10
#define IRQ_NO_DMA1_STR0            11      //DMA1 streams 0-6 are 11-17; stream 7 is 47
#define IRQ_NO_EXTI9_5              23
#define IRQ_NO_USART1               37
#define IRQ_NO_USART2               38
#define IRQ_NO_USART3               39
#define IRQ_NO_EXTI15_10            40
#define IRQ_NO_UART4                52
#define IRQ_NO_UART5                53
#define IRQ_NO_USART6               71
#define IRQ_NO_UART7                82
#define IRQ_NO_UART8                83
#define IRQ_NO_OTG_FS_EP1_OUT       98
#define IRQ_NO_OTG_FS_EP1_IN        99
#define IRQ_NO_OTG_FS_WKUP          100
#define IRQ_NO_OTG_FS               101	//USB2 OTG FS (user CN13)

/*
 *  NVIC IRQ (Interrupt Request) Priority: 0 is the most urgent, 15 the least. A lower number
 *  pre-empts a higher one.
 */

#define NVIC_IRQ_PRIORITY0          0
#define NVIC_IRQ_PRIORITY1          1
#define NVIC_IRQ_PRIORITY2          2
#define NVIC_IRQ_PRIORITY3          3
#define NVIC_IRQ_PRIORITY4          4
#define NVIC_IRQ_PRIORITY5          5
#define NVIC_IRQ_PRIORITY6          6
#define NVIC_IRQ_PRIORITY7          7
#define NVIC_IRQ_PRIORITY8          8
#define NVIC_IRQ_PRIORITY9          9
#define NVIC_IRQ_PRIORITY10         10
#define NVIC_IRQ_PRIORITY11         11
#define NVIC_IRQ_PRIORITY12         12
#define NVIC_IRQ_PRIORITY13         13
#define NVIC_IRQ_PRIORITY14         14
#define NVIC_IRQ_PRIORITY15         15

/*
 *  NVIC helpers for one IRQ_NO_* interrupt. ISER/ICER are write-1-to-act: a plain write, because
 *  reading ICER returns every enabled interrupt and a read-modify-write would disable all of them.
 *  Docs: PM0253 NVIC (ISER, ICER, IPR).
 */
static inline void nvic_enable_irq(uint8_t irq_number)
{
    NVIC->ISER[irq_number / 32U] = 1UL << (irq_number % 32U);
}

static inline void nvic_disable_irq(uint8_t irq_number)
{
    NVIC->ICER[irq_number / 32U] = 1UL << (irq_number % 32U);
}

//priority NVIC_IRQ_PRIORITY0..15; one byte per IRQ, only its top NO_PR_BITS_IMPLEMENTED bits exist
static inline void nvic_set_priority(uint8_t irq_number, uint32_t priority)
{
    NVIC->IP[irq_number] = (uint8_t)((priority & 0xFU) << (8U - NO_PR_BITS_IMPLEMENTED));
}

 #endif // STM32H743XX_H
