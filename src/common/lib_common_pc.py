import os
from Environments import *


sources = []
sources.append('main.c')
sources.append('led.c')
sources.append('serial.c')
sources.append('log.c')
sources.append('demo.c')
sources.append('status.c')

Import('common_defines')

env = get_x86_64_env()
env.Append(CPPPATH=['#src/include','#src/bsp/include','#src/os/include'])
env.Append(CPPDEFINES=common_defines)
source_obj = env.Object(sources)
env.Library('common',source_obj)