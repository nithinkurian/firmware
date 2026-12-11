# SCons script for the application library (libcommon.a) built with the ARM toolchain, for the
# h7-rtos and h7-free targets. Same sources as lib_common_pc.py, different compiler.
# Called by SConstruct; built into build/scons/libs/common/h7.
#
# Docs: readme.md "Code map"; docs/scons/scons-user.pdf.
import os
from Environments import *


sources = []
sources.append('main.c')
sources.append('led.c')
sources.append('serial.c')
sources.append('log.c')
sources.append('demo.c')
sources.append('status.c')

#From SConstruct: LOG=, COLOUR= and DEMO= choices (LOG_LEVEL, LOG_COLOUR, DEMO_*, DEMO_NAME) and GIT_REV
Import('common_defines')

env = get_stm32_env()
env.Append(CPPPATH=['#src/include','#src/bsp/include','#src/os/include'])
env.Append(CPPDEFINES=common_defines)
source_obj = env.Object(sources)
env.Library('common',source_obj)
