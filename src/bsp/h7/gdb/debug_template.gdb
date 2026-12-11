# Template for build/scons/<h7 target>/debug.gdb and debug_semi.gdb (target_h7.py fills it in):
# connect to OpenOCD, write the ELF to flash, reset and let it run, then stay in GDB (TUI) so you
# can interrupt (Ctrl-C), set breakpoints and inspect. The marker line below becomes
# "monitor arm semihosting enable" for debug_semi.gdb and is empty for debug.gdb.
# Used by './build.sh debug' and 'debugsemi' (run.sh).
#
# Docs: docs/guides/flashing_and_debugging.md "Generated GDB scripts"; docs/reference/gdb/GDB Cheat Sheet.pdf,
#       docs/reference/gdb/OpenOCD GDB Commands.txt
target remote localhost:3333
monitor reset init
load
##Semihosting##
monitor reset halt
monitor resume
