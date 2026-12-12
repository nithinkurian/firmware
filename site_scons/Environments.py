import os
from SCons.Environment import Environment
from SCons.Script import ARGUMENTS

#OPT=<level> on the command line, the same for every library and target.
#Default 0: every variable and line is where gdb expects it. g keeps debugging usable with some
#optimisation; 1, 2 and s (size) show what the compiler does to timing loops and missing volatiles.
opt_levels = ['0', 'g', '1', '2', 's']

def opt_flag():
	return '-O' + ARGUMENTS.get('OPT', '0')

def coverage_enabled():
	#COVERAGE=1: gcov on the PC build, and on h7 (not FreeRTOS sources); docs/guides/coverage.md
	return ARGUMENTS.get('COVERAGE', '0') == '1'

def append_coverage_flags(env):
	#--coverage = -fprofile-arcs -ftest-coverage; abs paths so gcovr / semihosting find .gcda
	if coverage_enabled():
		env.Append(CFLAGS='--coverage')
		env.Append(CFLAGS='-fprofile-abs-path')
		env.Append(CPPDEFINES='COVERAGE')
		# Strip abs(build/scons) components so GCOV_PREFIX yields short /tmp/firmware_gcda/libs/... paths
		from pathlib import Path
		build_scons = Path(env.Dir('#/build/scons').abspath)
		strip = len(build_scons.parts) - 1	# drop filesystem root
		env.Append(CPPDEFINES=('GCOV_PREFIX_STRIP', str(strip)))
		env.Append(LINKFLAGS='--coverage')

def get_stm32_env():
	#compilation_db: every compile is also recorded for compile_commands.json (see SConstruct)
	env = Environment(ENV={'PATH': os.environ['PATH']}, tools = ['default', 'textfile', 'compilation_db'])
	env.AppendENVPath('PATH', 'tools/gcc-arm-none-eabi-10.3-2021.10/bin/')
	env.VariantDir('build/scons/', '.', duplicate=0)
	env['CC'] = 'arm-none-eabi-gcc'
	env.Append(CFLAGS='-c') #no linking
	env.Append(CFLAGS='-mcpu=cortex-m7') #cortex-m7
	env.Append(CFLAGS='-mthumb') #thumb instruction set
	env.Append(CFLAGS='-mfloat-abi=hard') #use hardware floating point
	env.Append(CFLAGS='-std=gnu11') #gnu 11 standard
	env.Append(CFLAGS='-Wall')
	env.Append(CFLAGS=opt_flag())
	env.Append(CFLAGS='-g3')
	env.Append(CFLAGS='-ggdb')

	env.Append(CPPDEFINES='STM32')

	env.Append(LINKFLAGS='-mcpu=cortex-m7') #cortex-m7
	env.Append(LINKFLAGS='-mthumb') #thumb instruction set
	env.Append(LINKFLAGS='-mfloat-abi=hard') #use hardware floating point
	env.Append(LINKFLAGS='-Wl,--build-id') #image hash, printed in fault dumps (see stm32_ls.ld)
	link_libs_as_group(env)
	return env

#common, bsp and os call into each other (e.g. bsp fault handlers use log_write from common);
#a linker group rescans them until no new symbols resolve, so their order on the command line doesn't matter
def link_libs_as_group(env):
	env['_LIBFLAGS'] = '-Wl,--start-group ' + env['_LIBFLAGS'] + ' -Wl,--end-group'

def get_x86_64_env():
	env = Environment(tools = ['default', 'compilation_db'])
	env.VariantDir('build/scons/', '.', duplicate=0)
	env.Append(CFLAGS='-Wall')
	env.Append(CFLAGS=opt_flag())
	env.Append(CFLAGS='-g3')
	env.Append(CFLAGS='-ggdb')
	append_coverage_flags(env)

	env.Append(CPPDEFINES='X86_64')
	link_libs_as_group(env)
	return env
