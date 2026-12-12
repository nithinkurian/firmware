# SCons script for the application library (libapp.a): main(), the demo tasks, the status
# report and the console shell. The same sources for every board; lib_type ('h7' or 'pc', from SConstruct) picks the
# compiler. Built into build/scons/libs/app/<lib_type>.
#
# Docs: src/walkthrough.md "Folders"; docs/reference/scons/scons-user.pdf.
from Environments import *

sources = []
sources.append('main.c')
sources.append('demo.c')
sources.append('status.c')
sources.append('shell.c')

#From SConstruct: LOG=, COLOUR= and DEMO= choices (LOG_LEVEL, LOG_COLOUR, DEMO_*, DEMO_NAME) and GIT_REV
Import('lib_type', 'app_defines')

env = get_stm32_env() if lib_type == 'h7' else get_x86_64_env()
if lib_type == 'h7':
	append_coverage_flags(env)	#pc already has it from get_x86_64_env; FreeRTOS stays uninstrumented
env.Append(CPPPATH=['#src/app/include','#src/services/include','#src/bsp/include','#src/os/include'])
env.Append(CPPDEFINES=app_defines)
source_obj = env.Object(sources)
env.Library('app',source_obj)
