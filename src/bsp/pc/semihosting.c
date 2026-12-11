/*
 * Stand-in for rdimon's initialise_monitor_handles(), which main() calls on every target.
 * On the board it sets up semihosting output (firmware_semi.elf); on the PC stdout already works.
 *
 * Docs: docs/notes/flash_debug_semihosting.md "Where output goes".
 */
void initialise_monitor_handles(void)
{
}
