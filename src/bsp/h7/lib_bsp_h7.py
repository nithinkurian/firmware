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

Import('bsp_defines')

env = get_stm32_env()
env.Append(CPPDEFINES=bsp_defines)
env.Append(CPPPATH=['#src/include','#src/bsp/include','#src/os/include','#src/bsp/h7/include'])
source_obj = env.Object(source)
env.Library('bsp',source_obj)