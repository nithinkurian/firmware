/*
 * hal_board.h on the PC: fixed answers for the boot banner (board "pc", no build ID, reset cause
 * "process start", or "software reset" after cpu_reset()).
 *
 * Docs: src/bsp/include/hal_board.h.
 */
#include "hal_board.h"
#include <stdlib.h>

//Shown in the boot banner
const char * hal_board_name(void)
{
	return "pc";
}

//The PC build has no build ID note in a known place, so the boot line shows build=00000000.
//Fault decoding (./build.sh decode) is board only.
uint32_t hal_build_id(void)
{
	return 0;
}

#define HAL_RESET_ENV	"FIRMWARE_RESET"	//set by cpu_reset() in hal_cpu.c before it re-executes

//A host process has no reset flags: a fresh start, unless cpu_reset() started this copy. The
//variable is removed, so a program this one starts doesn't inherit it.
const char * hal_reset_cause(void)
{
	static const char *cause = NULL;
	if(cause == NULL)
	{
		cause = (getenv(HAL_RESET_ENV) != NULL) ? "software reset (cpu_reset re-executed the program)" : "process start";
		unsetenv(HAL_RESET_ENV);
	}
	return cause;
}
