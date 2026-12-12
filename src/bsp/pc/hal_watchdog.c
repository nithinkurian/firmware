/*
 * PC stub: no independent watchdog. Docs: src/bsp/include/hal_watchdog.h.
 */

#include "hal_watchdog.h"

void hal_watchdog_start(uint32_t timeout_ms)
{
	(void)timeout_ms;
}

void hal_watchdog_feed(void)
{
}
