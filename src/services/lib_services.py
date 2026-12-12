# SCons script for the services library (libservices.a): logging and its output (log_output.c), the
# LEDs and the driver lifecycle every HAL driver goes through (driver.c). Used by the
# application, the OS backends and the board code alike.
# lib_type ('h7' or 'pc', from SConstruct) picks the compiler. Built into
# build/scons/libs/services/<lib_type>.
#
# Docs: src/walkthrough.md "Folders"; docs/reference/scons/scons-user.pdf.
from Environments import *

sources = []
sources.append('log.c')
sources.append('log_output.c')
sources.append('led.c')
sources.append('bench_leds.c')
sources.append('driver.c')

#From SConstruct: LOG_LEVEL and LOG_COLOUR are used by log.c, LOG_OUT_* by log_output.c
Import('lib_type', 'app_defines')

env = get_stm32_env() if lib_type == 'h7' else get_x86_64_env()
if lib_type == 'h7':
	append_coverage_flags(env)
env.Append(CPPPATH=['#src/services/include','#src/bsp/include','#src/os/include'])
env.Append(CPPDEFINES=app_defines)
source_obj = env.Object(sources)
env.Library('services',source_obj)
