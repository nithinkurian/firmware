#ifndef HAL_BOARD_H
#define HAL_BOARD_H

/*
 * Facts about the board and the image, for the boot banner in main.c: board name, build ID,
 * reset cause. Implemented in src/bsp/h7/hal_board.c and src/bsp/pc/hal_board.c.
 *
 * Docs: docs/design/memory_and_startup.md "Faults" (how the build ID picks the ELF for decoding);
 *       RM0433 RCC chapter, RCC_RSR register (reset flags).
 */

#include <stdint.h>

//Short board name, the <board> part of the target name ("h7", "pc")
const char * hal_board_name(void);

//First 4 bytes of the GNU build ID, printed as %08lx; 0 when the image has none (PC build).
//The same value appears in the boot banner and fault dumps; './build.sh decode' matches it to an ELF.
uint32_t hal_build_id(void);

//Why the chip (re)started, read once from the reset status register, which is then cleared
//so the next reset reports only its own cause
const char * hal_reset_cause(void);

#endif // HAL_BOARD_H
