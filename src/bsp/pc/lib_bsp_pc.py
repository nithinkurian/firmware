# SCons script for the PC "board" library (libbsp.a for the pc target): the same HAL as
# src/bsp/h7, implemented with stdout, logging and sleeps (the UART, semihosting and SWO
# drivers all write to stdout). Called by SConstruct; built into build/scons/libs/bsp/pc.
#
# Docs: src/walkthrough.md "Folders"; docs/reference/scons/scons-user.pdf.
import os
from Environments import *

source = []
source.append('drv/hal_gpio.c')
source.append('drv/hal_usart.c')
source.append('hal_cpu.c')
source.append('hal_board.c')
source.append('hal_clock.c')
source.append('hal_processor_faults.c')
source.append('hal_demo.c')
source.append('hal_watchdog.c')
source.append('drv/hal_semihosting.c')
source.append('drv/hal_swo.c')
source.append('drv/hal_usb_cdc.c')
source.append('hal_usb.c')
source.append('drv/hal_eth.c')

Import('bsp_defines')

env = get_x86_64_env()
env.Append(CPPDEFINES=bsp_defines)
env.Append(CPPPATH=['#src/services/include','#src/bsp/include','#src/os/include'])
source_obj = env.Object(source)
env.Library('bsp',source_obj)
