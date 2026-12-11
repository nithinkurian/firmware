# Template for build/scons/<h7 target>/flash.gdb and flash_semi.gdb (target_h7.py fills it in):
# connect to OpenOCD, write the ELF to flash, reset and run, then disconnect.
# For flash.gdb the markers become nothing and "monitor exit" (OpenOCD stops, freeing the
# ST-LINK). For flash_semi.gdb they become "monitor arm semihosting enable" and nothing:
# OpenOCD has to keep running, because it answers every semihosting call (each log line).
# Used by './build.sh load', 'loadsemi' and 'semi' (run.sh).
#
# Docs: docs/guides/flashing_and_debugging.md "Generated GDB scripts"; docs/reference/gdb/OpenOCD GDB Commands.txt
target remote localhost:3333
monitor reset init
load
##Semihosting##
monitor reset halt
monitor resume
##Exit##
detach
quit
