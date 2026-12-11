# Template for build/scons/<h7 target>/flash.gdb (target_h7.py fills it in from LOG_OUT):
# connect to OpenOCD, write the ELF to flash, reset and run, then disconnect.
#   uart  the markers become nothing and "monitor exit" (OpenOCD stops, freeing the ST-LINK)
#   semi  "monitor arm semihosting enable" and nothing: OpenOCD has to keep running, because it
#         answers every semihosting call (each log line)
#   swo   nothing and nothing: OpenOCD keeps running to capture the SWO pin
# Used by './build.sh load', 'semi' and 'swo' (run.sh).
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
