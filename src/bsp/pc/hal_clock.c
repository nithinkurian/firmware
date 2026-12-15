/*
 * hal_clock.h on the PC: nothing to set up; the boot banner says "host".
 *
 * Docs: src/bsp/include/hal_clock.h; src/bsp/h7/hal_clock.c for the board's clock tree.
 */
#include "hal_clock.h"

//The host runs at whatever speed it runs; there is no clock tree to set up (CLOCK= is board only)
void hal_clock_init(void)
{
}

//For the boot banner: no clock was configured
const char *hal_clock_name(void)
{
	return "host";
}

void hal_clock_usb48_enable(void)
{
}
