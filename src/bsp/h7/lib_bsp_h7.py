# SCons script for the board support library of the STM32H743 Nucleo-144 (libbsp.a for h7-rtos
# and h7-free). Called by SConstruct; built into build/scons/libs/bsp/h7.
# syscalls.c is not here: target_h7.py links it into firmware.elf only (firmware_semi.elf uses rdimon).
# The linker script stm32_ls.ld is also used from target_h7.py.
#
# Docs: readme.md "Code map"; docs/scons/scons-user.pdf (Object, Library, CPPPATH, '#' = top dir).
import os
from Environments import *

source = []
source.append('hal_cpu.c')
source.append('hal_board.c')
source.append('hal_clock.c')
source.append('hal_gpio.c')
source.append('hal_usart.c')
source.append('hal_processor_faults.c')
source.append('hal_demo.c')
source.append('stm32_startup.c')
source.append('stm32h743xx_gpio_driver.c')
source.append('stm32h743xx_usart_driver.c')

#CLOCK= choice from SConstruct (CLOCK_HSI or CLOCK_PLL400), used by hal_clock.c
Import('bsp_defines')

env = get_stm32_env()
env.Append(CPPDEFINES=bsp_defines)
env.Append(CPPPATH=['#src/include','#src/bsp/include','#src/os/include','#src/bsp/h7/include'])
source_obj = env.Object(source)
env.Library('bsp',source_obj)
