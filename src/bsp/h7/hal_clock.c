/*
 * System clock, selected at build time with CLOCK=pll400 (default) or CLOCK=hsi.
 *
 *   hsi     SYSCLK = HSI 64 MHz, all buses 64 MHz, reset voltage scale (VOS3) and flash wait states
 *   pll400  SYSCLK = PLL1 P = 400 MHz from HSI, the most both silicon revisions (Y and V) allow in VOS1
 *             HSI 64 MHz / M 4 = 16 MHz reference, * N 50 = 800 MHz VCO, / P 2 = 400 MHz
 *             CPU 400 MHz, AXI/AHB 200 MHz (HPRE /2), APB1-4 100 MHz (/2 each)
 *
 * The order matters when going faster: core voltage up (VOS1) first, then flash wait states,
 * then the PLL, the bus prescalers, and the switch last. Running from flash with too few wait
 * states, or at 400 MHz in VOS3, gives random hard faults rather than a clean error.
 *
 * In both cases every USART/UART is clocked from HSI (64 MHz kernel clock), not from its APB
 * bus, so the baud rate setting (USART_KER_CLK in drv/hal_usart.c) is the same whatever the bus
 * clocks are.
 *
 * The register sequence follows RM0433 (sections 6 PWR, 4 FLASH, 8 RCC); pll400 has not been
 * run on hardware yet.
 *
 * Docs: RM0433 PWR (voltage scaling), FLASH (wait states vs. frequency table), RCC (PLL, clock
 *       tree diagram); Datasheet (frequency limits per voltage scale); docs/guides/demos.md
 *       (DEMO=mco2 to measure the clock on a pin).
 */

#include "hal_clock.h"
#include "stm32h743xx.h"
#include <stdint.h>

extern uint32_t SystemCoreClock;

//Bits of the PWR, FLASH and RCC registers (stm32h743xx.h) used only here
//PWR: power supply and core voltage
#define PWR_CR3_BYPASS		(1U << 0)	//LDO bypassed (external core supply)
#define PWR_CR3_LDOEN		(1U << 1)	//core supplied by the internal LDO
#define PWR_CR3_SCUEN		(1U << 2)	//supply configuration update enable
#define PWR_CSR1_ACTVOSRDY	(1U << 13)	//supply ready at the current voltage scale
#define PWR_D3CR_VOSRDY		(1U << 13)	//new voltage scale reached
#define PWR_D3CR_VOS_Pos	14U
#define PWR_D3CR_VOS1		3U			//VOS field value for scale 1 (highest voltage)

//FLASH_ACR: read latency, which must match the AXI clock and the voltage scale
#define FLASH_ACR_LATENCY_Pos		0U	//wait states, 3 bits
#define FLASH_ACR_WRHIGHFREQ_Pos	4U	//programming delay, 2 bits

//RCC: PLL control and system clock switch
#define RCC_CR_PLL1ON		(1U << 24)
#define RCC_CR_PLL1RDY		(1U << 25)	//PLL1 locked
#define RCC_CFGR_SW_PLL1	3U			//SW/SWS value for PLL1 P as the system clock
#define RCC_CFGR_SWS_Pos	3U			//SWS: the clock actually in use, follows SW once switched
#define USART234578SEL_Pos	0U	//D2CCIP2R[2:0]: USART2/3, UART4/5/7/8
#define USART16SEL_Pos		3U	//D2CCIP2R[5:3]: USART1/6
#define USARTSEL_HSI		3U	//value of either field for hsi_ker_ck
#define USBSEL_Pos		20U	//D2CCIP2R[21:20]: USB kernel clock
#define USBSEL_HSI48		3U	//hsi48_ck
#define RCC_CR_HSI48ON		(1U << 12)
#define RCC_CR_HSI48RDY		(1U << 13)
#define PWR_CR3_USB33DEN	(1U << 24)	//USB VDD33USB voltage detector
#define PWR_CR3_USBREGEN	(1U << 25)	//USB regulator enable (when present)

//Every USART/UART kernel clock = HSI, so the baud rate doesn't depend on the bus clocks
static void usart_clock_from_hsi(void)
{
	RCC->D2CCIP2R = (RCC->D2CCIP2R & ~((0x7UL << USART234578SEL_Pos) | (0x7UL << USART16SEL_Pos)))
	              | (USARTSEL_HSI << USART234578SEL_Pos) | (USARTSEL_HSI << USART16SEL_Pos);
}

//48 MHz for USB2 OTG FS (CN13 user USB / TinyUSB CDC). Safe to call more than once.
void hal_clock_usb48_enable(void)
{
	PWR->CR3 |= PWR_CR3_USB33DEN;
	RCC->CR |= RCC_CR_HSI48ON;
	while(!(RCC->CR & RCC_CR_HSI48RDY));
	RCC->D2CCIP2R = (RCC->D2CCIP2R & ~(3UL << USBSEL_Pos)) | (USBSEL_HSI48 << USBSEL_Pos);
}

#if defined(CLOCK_PLL400)

//HSI 64 MHz -> PLL1 400 MHz in the order the file header gives; each step waits for its ready flag
static void switch_to_pll400(void)
{
	//Supply: LDO (the Nucleo-H743ZI has no SMPS). CR3 can be written once after power-up.
	PWR->CR3 = (PWR->CR3 & ~(PWR_CR3_SCUEN | PWR_CR3_BYPASS)) | PWR_CR3_LDOEN;
	while(!(PWR->CSR1 & PWR_CSR1_ACTVOSRDY));

	//Core voltage scale 1, needed above 300 MHz (VOS2) on the CPU
	PWR->D3CR = (PWR->D3CR & ~(3U << PWR_D3CR_VOS_Pos)) | (PWR_D3CR_VOS1 << PWR_D3CR_VOS_Pos);
	while(!(PWR->D3CR & PWR_D3CR_VOSRDY));

	//Flash at AXI 200 MHz in VOS1: 2 wait states, WRHIGHFREQ 2 (185-225 MHz).
	//Read back: the new latency must be in effect before the clock goes up.
	FLASH_IF->ACR = (FLASH_IF->ACR & ~0x3FU) | (2U << FLASH_ACR_WRHIGHFREQ_Pos) | (2U << FLASH_ACR_LATENCY_Pos);
	while((FLASH_IF->ACR & 0x3FU) != ((2U << FLASH_ACR_WRHIGHFREQ_Pos) | 2U));

	//PLL1 from HSI: PLLSRC = 0 (HSI), DIVM1 = 4
	RCC->PLLCKSELR = (RCC->PLLCKSELR & ~((0x3FU << 4) | 0x3U)) | (4U << 4);
	//16 MHz reference: PLL1RGE = 3 (8-16 MHz), wide VCO (VCOSEL = 0), integer mode (FRACEN = 0),
	//P, Q and R outputs enabled
	RCC->PLLCFGR = (RCC->PLLCFGR & ~0xFU) | (3U << 2) | (7U << 16);
	//Dividers hold value - 1: N = 50, P = 2 (400 MHz), Q = 4 (200 MHz), R = 2 (400 MHz)
	RCC->PLL1DIVR = (49U << 0) | (1U << 9) | (3U << 16) | (1U << 24);
	RCC->CR |= RCC_CR_PLL1ON;
	while(!(RCC->CR & RCC_CR_PLL1RDY));

	//Bus prescalers before the switch, so no bus runs above its limit even for a moment:
	//D1CPRE /1, HPRE /2 (AXI/AHB 200 MHz), D1PPRE /2 (APB3), D2PPRE1/2 /2 (APB1/2), D3PPRE /2 (APB4)
	RCC->D1CFGR = (0U << 8) | (4U << 4) | (8U << 0);
	RCC->D2CFGR = (4U << 8) | (4U << 4);
	RCC->D3CFGR = (4U << 4);

	RCC->CFGR = (RCC->CFGR & ~0x7U) | RCC_CFGR_SW_PLL1;
	while(((RCC->CFGR >> RCC_CFGR_SWS_Pos) & 0x7U) != RCC_CFGR_SW_PLL1);

	SystemCoreClock = 400000000U;
}

void hal_clock_init(void)
{
	usart_clock_from_hsi();
	switch_to_pll400();
}

const char *hal_clock_name(void)
{
	return "PLL1 400 MHz (HSI)";
}

#else

//CLOCK=hsi: stay on the reset clock that SystemInit left; only the USART clock is chosen
void hal_clock_init(void)
{
	usart_clock_from_hsi();
	SystemCoreClock = HSI_CLK;
}

const char *hal_clock_name(void)
{
	return "HSI 64 MHz";
}

#endif
