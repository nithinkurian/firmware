target remote localhost:3333
monitor reset init
load
##Semihosting##
monitor reset halt
monitor resume
monitor exit
detach
quit
