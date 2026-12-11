# Template for build/scons/<h7 target>/debug.gdb (target_h7.py fills it in from LOG_OUT):
# connect to OpenOCD, write the ELF to flash, reset and let it run, then stay in GDB (TUI) so you
# can interrupt (Ctrl-C), set breakpoints and inspect. The marker line below becomes
# "monitor arm semihosting enable" for a LOG_OUT=semi build and is empty otherwise.
# Used by './build.sh debug' (run.sh).
#
# Docs: docs/guides/flashing_and_debugging.md "Generated GDB scripts"; docs/reference/gdb/GDB Cheat Sheet.pdf,
#       docs/reference/gdb/OpenOCD GDB Commands.txt
target remote localhost:3333
monitor reset init
load
##Semihosting##
monitor reset halt
monitor resume
