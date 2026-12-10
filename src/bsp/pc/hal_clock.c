#include "hal_clock.h"

//The host runs at whatever speed it runs; there is no clock tree to set up (CLOCK= is board only)
void hal_clock_init(void)
{
}

const char *hal_clock_name(void)
{
	return "host";
}
