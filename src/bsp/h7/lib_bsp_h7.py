# SCons script for the board support library of the STM32H743 Nucleo-144 (libbsp.a for h7-rtos
# and h7-free). Called by SConstruct; built into build/scons/libs/bsp/h7.
#   hal_*.c     this board's implementation of src/bsp/include/hal_*.h: the drivers (driver.h
#               lifecycle) and the other HAL functions
#   ll/         low-level register helpers for GPIO, USART and NVIC: no state, no lifecycle
#   include/    register definitions: the STM32H743 (stm32h743xx.h) and the Cortex-M7 core
#   startup/    vector table and Reset_Handler; syscalls.c and the linker script stm32_ls.ld are
#               not in this library: target_h7.py uses them directly
#   gdb/        templates for the generated flash/debug GDB scripts (target_h7.py)
#
# Docs: src/README.md "Folders"; docs/reference/scons/scons-user.pdf (Object, Library, CPPPATH, '#' = top dir).
import os
from Environments import *

source = []
source.append('hal_cpu.c')
source.append('hal_board.c')
source.append('hal_clock.c')
source.append('hal_gpio.c')
source.append('hal_usart.c')
source.append('hal_semihosting.c')
source.append('hal_swo.c')
source.append('hal_processor_faults.c')
source.append('hal_demo.c')
source.append('startup/stm32_startup.c')
source.append('ll/ll_gpio.c')
source.append('ll/ll_usart.c')

#CLOCK= choice from SConstruct (CLOCK_HSI or CLOCK_PLL400), used by hal_clock.c
Import('bsp_defines')

env = get_stm32_env()
env.Append(CPPDEFINES=bsp_defines)
env.Append(CPPPATH=['#src/services/include','#src/bsp/include','#src/os/include','#src/bsp/h7/include','#src/bsp/h7/ll'])
source_obj = env.Object(source)
env.Library('bsp',source_obj)
