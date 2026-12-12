#ifndef HAL_WATCHDOG_H
#define HAL_WATCHDOG_H

/*
 * Independent watchdog (IWDG1 on the H7): resets the chip if it is not fed in time. Started once
 * from main(); the blink task feeds it. The PC stubs do nothing.
 *
 * Docs: docs/roadmap.md "Watchdog (IWDG1)"; RM0433 IWDG chapter; DBGMCU APB4FZ1 DBG_IWDG1.
 */

#include <stdint.h>

//Freeze IWDG1 while the debugger halts the core, then start it with about timeout_ms (board: ~2 s).
//Once started it cannot be stopped except by a reset. No-op on the PC.
void hal_watchdog_start(uint32_t timeout_ms);

//Reload the countdown (KR = 0xAAAA). Call often enough from a running task. No-op on the PC.
void hal_watchdog_feed(void);

#endif // HAL_WATCHDOG_H
