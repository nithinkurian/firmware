/*
 * hal_board.h for the STM32H743 Nucleo-144: board name, build ID and reset cause, all printed in
 * the boot banner by main.c.
 *
 * Docs: docs/design/memory_and_startup.md "Faults" (build ID and decoding); stm32_ls.ld
 *       (.note.gnu.build-id); RM0433 RCC chapter, RCC_RSR.
 */

#include "hal_board.h"
#include "stm32h743xx.h"
#include <stdbool.h>
#include <stddef.h>

//GNU build ID note placed in flash by stm32_ls.ld: namesz, descsz, type, "GNU\0", then the hash
extern const uint8_t __build_id_start[];

//RCC_RSR (RM0433 8.7.40). Several flags can be set together (a power-on also sets PINRSTF and
//BORRSTF), so they are checked from the most specific cause to the most general.
#define RCC_RSR_RMVF		(1U << 16)	//write 1: clear all reset flags
#define RCC_RSR_BORRSTF		(1U << 21)	//brown-out: supply fell below the BOR threshold
#define RCC_RSR_PINRSTF		(1U << 22)	//NRST pin was low (also set by every other reset)
#define RCC_RSR_PORRSTF		(1U << 23)	//power-on / power-down reset
#define RCC_RSR_SFTRSTF		(1U << 24)	//SYSRESETREQ from the core (software or debugger)
#define RCC_RSR_IWDG1RSTF	(1U << 26)	//independent watchdog timed out
#define RCC_RSR_WWDG1RSTF	(1U << 28)	//window watchdog timed out
#define RCC_RSR_LPWRRSTF	(1U << 30)	//illegal Stop/Standby entry (option bytes forbid it)

//The <board> part of the target name, for the boot banner
const char * hal_board_name(void)
{
	return "h7";
}

//First 4 bytes of the linker's hash of the image. The same hash is in the ELF, which is how
//'./build.sh decode' finds the ELF that matches a fault report.
uint32_t hal_build_id(void)
{
	//16 = the note header: namesz (4) + descsz (4) + type (4) + "GNU\0" (4)
	const uint8_t *hash = __build_id_start + 16;
	return ((uint32_t)hash[0] << 24) | ((uint32_t)hash[1] << 16) | ((uint32_t)hash[2] << 8) | hash[3];
}

//Why the chip last reset. The flags are cleared after reading, so the next reset reports only its
//own cause; the answer is kept for later calls.
const char * hal_reset_cause(void)
{
	static const char *cause = NULL;
	if(cause != NULL)
	{
		return cause;
	}

	uint32_t rsr = RCC->RSR;
	if(rsr & RCC_RSR_PORRSTF)        cause = "power-on";
	else if(rsr & RCC_RSR_BORRSTF)   cause = "brown-out (supply dipped)";
	else if(rsr & RCC_RSR_IWDG1RSTF) cause = "independent watchdog (IWDG1)";
	else if(rsr & RCC_RSR_WWDG1RSTF) cause = "window watchdog (WWDG1)";
	else if(rsr & RCC_RSR_LPWRRSTF)  cause = "low-power mode entry error";
	else if(rsr & RCC_RSR_SFTRSTF)   cause = "software reset (SYSRESETREQ: debugger reset or NVIC_SystemReset)";
	else if(rsr & RCC_RSR_PINRSTF)   cause = "NRST pin (reset button or ST-LINK)";
	else                             cause = "unknown";

	RCC->RSR |= RCC_RSR_RMVF;
	return cause;
}
