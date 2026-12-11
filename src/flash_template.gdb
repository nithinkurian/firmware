# Template for build/scons/<h7 target>/flash.gdb and flash_semi.gdb (target_h7.py fills it in):
# connect to OpenOCD, write the ELF to flash, reset and run, then disconnect.
# The marker line below becomes "monitor arm semihosting enable" for flash_semi.gdb and is
# empty for flash.gdb. Used by './build.sh load' and 'loadsemi' (run.sh).
#
# Docs: docs/notes/flash_debug_semihosting.md "Generated GDB scripts"; docs/gdb/OpenOCD GDB Commands.txt
target remote localhost:3333
monitor reset init
load
##Semihosting##
monitor reset halt
monitor resume
monitor exit
detach
quit
