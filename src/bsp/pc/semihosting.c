/*
 * Stand-in for rdimon's initialise_monitor_handles(), which main() calls on every target.
 * On the board it sets up semihosting output (firmware_semi.elf); on the PC stdout already works.
 *
 * Docs: docs/guides/flashing_and_debugging.md "Where output goes".
 */
void initialise_monitor_handles(void)
{
}
