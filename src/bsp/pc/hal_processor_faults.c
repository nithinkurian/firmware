/*
 * hal_processor_faults.h on the PC: nothing to enable.
 *
 * Docs: src/bsp/include/hal_processor_faults.h; docs/reference/gdb/pc_executable_debug.txt (debugging a
 *       crash of the PC build).
 */
#include "hal_processor_faults.h"

//A crash on the PC is a signal (SIGSEGV, SIGFPE...) that the host reports; run under gdb to debug
void enable_processor_faults(void)
{
}
