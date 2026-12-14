#ifndef ETH_REGS_H
#define ETH_REGS_H

/*
 * STM32H743 ETH (DWMAC) register block and bits used by drv/hal_eth.c.
 * Layout matches RM0433 / CMSIS ETH_TypeDef; only the fields we touch are named.
 */

#include "stm32h743xx.h"
#include <stddef.h>
#include <stdint.h>

#define ETH_BASEADDR	(AHB1_PERIPH_BASEADDR + 0x8000U)	/* 0x40028000 */

typedef struct
{
	__vol uint32_t MACCR;
	__vol uint32_t MACECR;
	__vol uint32_t MACPFR;
	__vol uint32_t MACWTR;
	__vol uint32_t MACHT0R;
	__vol uint32_t MACHT1R;
	uint32_t RESERVED1[14];
	__vol uint32_t MACVTR;
	uint32_t RESERVED2;
	__vol uint32_t MACVHTR;
	uint32_t RESERVED3;
	__vol uint32_t MACVIR;
	__vol uint32_t MACIVIR;
	uint32_t RESERVED4[2];
	__vol uint32_t MACTFCR;
	uint32_t RESERVED5[7];
	__vol uint32_t MACRFCR;
	uint32_t RESERVED6[7];
	__vol uint32_t MACISR;
	__vol uint32_t MACIER;
	__vol uint32_t MACRXTXSR;
	uint32_t RESERVED7;
	__vol uint32_t MACPCSR;
	__vol uint32_t MACRWKPFR;
	uint32_t RESERVED8[2];
	__vol uint32_t MACLCSR;
	__vol uint32_t MACLTCR;
	__vol uint32_t MACLETR;
	__vol uint32_t MAC1USTCR;
	uint32_t RESERVED9[12];
	__vol uint32_t MACVR;
	__vol uint32_t MACDR;
	uint32_t RESERVED10;
	__vol uint32_t MACHWF0R;
	__vol uint32_t MACHWF1R;
	__vol uint32_t MACHWF2R;
	uint32_t RESERVED11[54];
	__vol uint32_t MACMDIOAR;
	__vol uint32_t MACMDIODR;
	uint32_t RESERVED12[2];
	__vol uint32_t MACARPAR;
	uint32_t RESERVED13[59];
	__vol uint32_t MACA0HR;
	__vol uint32_t MACA0LR;
	__vol uint32_t MACA1HR;
	__vol uint32_t MACA1LR;
	__vol uint32_t MACA2HR;
	__vol uint32_t MACA2LR;
	__vol uint32_t MACA3HR;
	__vol uint32_t MACA3LR;
	uint32_t RESERVED14[248];
	__vol uint32_t MMCCR;
	__vol uint32_t MMCRIR;
	__vol uint32_t MMCTIR;
	__vol uint32_t MMCRIMR;
	__vol uint32_t MMCTIMR;
	uint32_t RESERVED15[14];
	__vol uint32_t MMCTSCGPR;
	__vol uint32_t MMCTMCGPR;
	uint32_t RESERVED16[5];
	__vol uint32_t MMCTPCGR;
	uint32_t RESERVED17[10];
	__vol uint32_t MMCRCRCEPR;
	__vol uint32_t MMCRAEPR;
	uint32_t RESERVED18[10];
	__vol uint32_t MMCRUPGR;
	uint32_t RESERVED19[9];
	__vol uint32_t MMCTLPIMSTR;
	__vol uint32_t MMCTLPITCR;
	__vol uint32_t MMCRLPIMSTR;
	__vol uint32_t MMCRLPITCR;
	uint32_t RESERVED20[65];
	__vol uint32_t MACL3L4C0R;
	__vol uint32_t MACL4A0R;
	uint32_t RESERVED21[2];
	__vol uint32_t MACL3A0R0R;
	__vol uint32_t MACL3A1R0R;
	__vol uint32_t MACL3A2R0R;
	__vol uint32_t MACL3A3R0R;
	uint32_t RESERVED22[4];
	__vol uint32_t MACL3L4C1R;
	__vol uint32_t MACL4A1R;
	uint32_t RESERVED23[2];
	__vol uint32_t MACL3A0R1R;
	__vol uint32_t MACL3A1R1R;
	__vol uint32_t MACL3A2R1R;
	__vol uint32_t MACL3A3R1R;
	uint32_t RESERVED24[108];
	__vol uint32_t MACTSCR;
	__vol uint32_t MACSSIR;
	__vol uint32_t MACSTSR;
	__vol uint32_t MACSTNR;
	__vol uint32_t MACSTSUR;
	__vol uint32_t MACSTNUR;
	__vol uint32_t MACTSAR;
	uint32_t RESERVED25;
	__vol uint32_t MACTSSR;
	uint32_t RESERVED26[3];
	__vol uint32_t MACTTSSNR;
	__vol uint32_t MACTTSSSR;
	uint32_t RESERVED27[2];
	__vol uint32_t MACACR;
	uint32_t RESERVED28;
	__vol uint32_t MACATSNR;
	__vol uint32_t MACATSSR;
	__vol uint32_t MACTSIACR;
	__vol uint32_t MACTSEACR;
	__vol uint32_t MACTSICNR;
	__vol uint32_t MACTSECNR;
	uint32_t RESERVED29[4];
	__vol uint32_t MACPPSCR;
	uint32_t RESERVED30[3];
	__vol uint32_t MACPPSTTSR;
	__vol uint32_t MACPPSTTNR;
	__vol uint32_t MACPPSIR;
	__vol uint32_t MACPPSWR;
	uint32_t RESERVED31[12];
	__vol uint32_t MACPOCR;
	__vol uint32_t MACSPI0R;
	__vol uint32_t MACSPI1R;
	__vol uint32_t MACSPI2R;
	__vol uint32_t MACLMIR;
	uint32_t RESERVED32[11];
	__vol uint32_t MTLOMR;
	uint32_t RESERVED33[7];
	__vol uint32_t MTLISR;
	uint32_t RESERVED34[55];
	__vol uint32_t MTLTQOMR;
	__vol uint32_t MTLTQUR;
	__vol uint32_t MTLTQDR;
	uint32_t RESERVED35[8];
	__vol uint32_t MTLQICSR;
	__vol uint32_t MTLRQOMR;
	__vol uint32_t MTLRQMPOCR;
	__vol uint32_t MTLRQDR;
	uint32_t RESERVED36[177];
	__vol uint32_t DMAMR;
	__vol uint32_t DMASBMR;
	__vol uint32_t DMAISR;
	__vol uint32_t DMADSR;
	uint32_t RESERVED37[60];
	__vol uint32_t DMACCR;
	__vol uint32_t DMACTCR;
	__vol uint32_t DMACRCR;
	uint32_t RESERVED38[2];
	__vol uint32_t DMACTDLAR;
	uint32_t RESERVED39;
	__vol uint32_t DMACRDLAR;
	__vol uint32_t DMACTDTPR;
	uint32_t RESERVED40;
	__vol uint32_t DMACRDTPR;
	__vol uint32_t DMACTDRLR;
	__vol uint32_t DMACRDRLR;
	__vol uint32_t DMACIER;
	__vol uint32_t DMACRIWTR;
	__vol uint32_t DMACSFCSR;
	uint32_t RESERVED41;
	__vol uint32_t DMACCATDR;
	uint32_t RESERVED42;
	__vol uint32_t DMACCARDR;
	uint32_t RESERVED43;
	__vol uint32_t DMACCATBR;
	uint32_t RESERVED44;
	__vol uint32_t DMACCARBR;
	__vol uint32_t DMACSR;
	uint32_t RESERVED45[2];
	__vol uint32_t DMACMFCR;
} ETH_TypeDef;

#define ETH	((ETH_TypeDef *)ETH_BASEADDR)

_Static_assert(offsetof(ETH_TypeDef, MACMDIOAR) == 0x200, "ETH MACMDIOAR");
_Static_assert(offsetof(ETH_TypeDef, MACA0HR) == 0x300, "ETH MACA0HR");
_Static_assert(offsetof(ETH_TypeDef, DMAMR) == 0x1000, "ETH DMAMR");
_Static_assert(offsetof(ETH_TypeDef, DMACCR) == 0x1100, "ETH DMACCR");

/* RCC_AHB1ENR */
#define RCC_AHB1ENR_ETH1MACEN	(1UL << 15)
#define RCC_AHB1ENR_ETH1TXEN	(1UL << 16)
#define RCC_AHB1ENR_ETH1RXEN	(1UL << 17)

/* SYSCFG_PMCR EPIS_SEL: RMII = 100b */
#define SYSCFG_PMCR_EPIS_SEL_Pos	21U
#define SYSCFG_PMCR_EPIS_SEL_RMII	(4UL << SYSCFG_PMCR_EPIS_SEL_Pos)

#define ETH_DMAMR_SWR		(1UL << 0)
#define ETH_MACCR_RE		(1UL << 0)
#define ETH_MACCR_TE		(1UL << 1)
#define ETH_MACCR_PRELEN_Pos	2U
#define ETH_MACCR_DM		(1UL << 13)
#define ETH_MACCR_FES		(1UL << 14)
#define ETH_MACCR_ACS		(1UL << 20)
#define ETH_MACCR_CST		(1UL << 21)

#define ETH_MACPFR_PR		(1UL << 0)	/* promiscuous — easier bring-up */

#define ETH_MACMDIOAR_MB	(1UL << 0)
#define ETH_MACMDIOAR_MOC_Pos	2U
#define ETH_MACMDIOAR_MOC_WRITE	(1UL << ETH_MACMDIOAR_MOC_Pos)
#define ETH_MACMDIOAR_MOC_READ	(3UL << ETH_MACMDIOAR_MOC_Pos)
#define ETH_MACMDIOAR_CR_Pos	8U
#define ETH_MACMDIOAR_RDA_Pos	16U
#define ETH_MACMDIOAR_PA_Pos	21U

#define ETH_DMACCR_DSL_Pos	18U
#define ETH_DMACCR_DSL_64BIT	(4UL << ETH_DMACCR_DSL_Pos)

#define ETH_DMACTCR_ST		(1UL << 0)
#define ETH_DMACRCR_SR		(1UL << 0)
#define ETH_DMACRCR_RBSZ_Pos	1U

#define ETH_DMACSR_TBU		(1UL << 2)	/* Tx buffer unavailable — clear to resume */
#define ETH_DMASBMR_AAL		(1UL << 12)

#define ETH_DMADESC_OWN		(1UL << 31)
/* TDES3 read format (RM0433): FD bit 29, LD bit 28 (same as Cube ETH_DMATXNDESCRF_*). */
#define ETH_DMATXNDESCRF_FD	(1UL << 29)
#define ETH_DMATXNDESCRF_LD	(1UL << 28)
#define ETH_DMATXNDESCRF_CIC_Pos	16U
#define ETH_DMATXNDESCRF_B1L_Msk	0x3FFFU
#define ETH_DMARXNDESCRF_BUF1V	(1UL << 24)
#define ETH_DMARXNDESCRF_IOC	(1UL << 30)
#define ETH_DMARXNDESCWBF_FD	(1UL << 29)
#define ETH_DMARXNDESCWBF_LD	(1UL << 28)
#define ETH_DMARXNDESCWBF_ES	(1UL << 15)
#define ETH_DMARXNDESCWBF_PL_Msk	0x7FFFU

typedef struct
{
	__vol uint32_t DESC0;
	__vol uint32_t DESC1;
	__vol uint32_t DESC2;
	__vol uint32_t DESC3;
} eth_dma_desc_t;

#endif /* ETH_REGS_H */
