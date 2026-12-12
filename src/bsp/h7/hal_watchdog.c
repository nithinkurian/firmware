/*
 * IWDG1 on the STM32H743: LSI (~32 kHz), ~2 s timeout by default from main.
 * Docs: src/bsp/include/hal_watchdog.h; RM0433 "Independent watchdog (IWDG)"
 *       (configure with window disabled: start, unlock, PR/RLR, wait, reload).
 */

#include "hal_watchdog.h"
#include "stm32h743xx.h"

#define IWDG_KR_WRITE		0x5555U
#define IWDG_KR_START		0xCCCCU
#define IWDG_KR_RELOAD		0xAAAAU
#define IWDG_SR_PVU			(1UL << 0)
#define IWDG_SR_RVU			(1UL << 1)
#define DBGMCU_APB4FZ1_IWDG1	(1UL << 18)	//freeze IWDG1 when the core is halted
#define LSI_HZ				32000U

void hal_watchdog_start(uint32_t timeout_ms)
{
	//Prescaler /32 (PR=3): 1 ms per count at 32 kHz. RLR max 4095 -> about 4.1 s.
	uint32_t ms = (timeout_ms == 0U) ? 2000U : timeout_ms;
	if(ms > 4095U)
	{
		ms = 4095U;
	}

	//RM0433: start first (hardware turns LSI on), then unlock and set PR/RLR. Writing PR/RLR
	//before LSI runs leaves PVU/RVU stuck and this function never returns.
	IWDG1->KR = IWDG_KR_START;
	IWDG1->KR = IWDG_KR_WRITE;
	IWDG1->PR = 3U;			//divider /32 -> 1 ms per count at LSI_HZ
	IWDG1->RLR = ms - 1U;	//(RLR+1) ms
	while((IWDG1->SR & (IWDG_SR_PVU | IWDG_SR_RVU)) != 0U)
	{
	}
	(void)LSI_HZ;
	IWDG1->KR = IWDG_KR_RELOAD;

	//After start: freeze while the debugger holds the core (else every breakpoint resets)
	DBGMCU->APB4FZ1 |= DBGMCU_APB4FZ1_IWDG1;
}

void hal_watchdog_feed(void)
{
	IWDG1->KR = IWDG_KR_RELOAD;
}
