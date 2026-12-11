import subprocess
import sys

#(target name, board, os): the board is src/bsp/<board>, the OS is src/os/<os>,
#and target_<board>.py holds the board's link/output rules
#  boards: h7 = STM32H743ZI Nucleo-144, pc = x86_64 host
#  OSes:   rtos = custom RTOS, free = FreeRTOS, pthread = pthreads (pc only, so that target is just "pc")
fw_targets = [
	('h7-rtos', 'h7', 'rtos'),
	('h7-free', 'h7', 'free'),
	('pc',      'pc', 'pthread'),
]

#DEMO=<name> on the command line selects an experiment in src/common/demo.c
demos = {
	'none':           None,
	'fault_undef':    'DEMO_FAULT_UNDEFINED_INSTRUCTION',
	'fault_invstate': 'DEMO_FAULT_INVALID_STATE',
	'fault_div0':     'DEMO_FAULT_DIVIDE_BY_ZERO',
	'fault_div0_task':'DEMO_FAULT_DIVIDE_BY_ZERO_IN_TASK',
	'fpu_tasks':      'DEMO_FPU_TASKS',
	'mco2':           'DEMO_MCO2_OUTPUT',
}
demo = ARGUMENTS.get('DEMO', 'none')
if demo not in demos:
	print('Unknown DEMO=' + demo + ', choose one of: ' + ', '.join(demos))
	Exit(2)
#LOG=err|wrn|inf|dbg sets the log level, COLOUR=0 turns off ANSI colours (see src/include/log.h)
log_levels = {'err': 1, 'wrn': 2, 'inf': 3, 'dbg': 4}
log = ARGUMENTS.get('LOG', 'dbg')	#default: everything, debug lines included
if log not in log_levels:
	print('Unknown LOG=' + log + ', choose one of: ' + ', '.join(log_levels))
	Exit(2)
colour = ARGUMENTS.get('COLOUR', '1')
#OPT=0|g|1|2|s, applied in site_scons/Environments.py
from Environments import opt_levels
if ARGUMENTS.get('OPT', '0') not in opt_levels:
	print('Unknown OPT=' + ARGUMENTS.get('OPT') + ', choose one of: ' + ', '.join(opt_levels))
	Exit(2)

#Defines for the common library only (main.c, log.c)
common_defines = ['LOG_LEVEL=' + str(log_levels[log]), 'LOG_COLOUR=' + ('0' if colour == '0' else '1')]
if demos[demo]:
	common_defines.append(demos[demo])
	common_defines.append('DEMO_NAME=\\"' + demo + '\\"')
#Git revision for the boot banner; "-dirty" means uncommitted changes were built
try:
	git_rev = subprocess.check_output(['git', 'describe', '--always', '--dirty'], stderr=subprocess.DEVNULL, text=True).strip()
except (OSError, subprocess.CalledProcessError):
	git_rev = 'unknown'
common_defines.append('GIT_REV=\\"' + git_rev + '\\"')
Export('common_defines')

#CLOCK=pll400|hsi selects the board's system clock (src/bsp/h7/hal_clock.c), board libraries only
clocks = {'hsi': 'CLOCK_HSI', 'pll400': 'CLOCK_PLL400'}
clock = ARGUMENTS.get('CLOCK', 'pll400')
if clock not in clocks:
	print('Unknown CLOCK=' + clock + ', choose one of: ' + ', '.join(clocks))
	Exit(2)
bsp_defines = [clocks[clock]]
Export('bsp_defines')

for target_name, board, os_name in fw_targets:
	Alias(target_name, 'build/scons/'+target_name+'/')
	print(target_name)
	SConscript('target_'+board+'.py',
		variant_dir='build/scons/'+target_name+'/',
		src_dir='src', duplicate=False,
		exports={'board': board, 'os_name': os_name, 'target_name': target_name})

run_script = Install('build/scons', 'run.sh')
AddPostAction(run_script, Chmod('$TARGET', 0o755))

Alias('libs', 'build/scons/libs/')

#Each lib is built by <src_dir>/lib_<lib>_<lib_type>.py into build/scons/libs/<lib>/<lib_type>
libs = [
	{"src_dir":"src/common",     "lib":"common", "lib_type":"pc"},
	{"src_dir":"src/common",     "lib":"common", "lib_type":"h7"},
	{"src_dir":"src/bsp/pc",     "lib":"bsp",    "lib_type":"pc"},
	{"src_dir":"src/bsp/h7",     "lib":"bsp",    "lib_type":"h7"},
	{"src_dir":"src/os/pthread", "lib":"os",     "lib_type":"pthread"},
	{"src_dir":"src/os/free",    "lib":"os",     "lib_type":"free"},
	{"src_dir":"src/os/rtos",    "lib":"os",     "lib_type":"rtos"},
]

for lib in libs:
	SConscript(lib['src_dir']+'/lib_'+lib['lib']+'_'+lib['lib_type']+'.py', 
		variant_dir='build/scons/libs/'+lib['lib']+'/'+lib['lib_type'],
		src_dir=lib['src_dir'], duplicate=False)

#compile_commands.json in the top folder, for clangd (go to definition, errors as you type).
#SCons records every compile in build/compile_commands_all.json; some files are compiled more than
#once (src/common for pc and h7, src/os/kernel for rtos and pthread, syscalls.c per h7 target), and
#clangd wants one entry per file, so the board build is kept: h7-rtos first, then FreeRTOS, then PC.
#The ARM compiler is written with its full path so clangd (--query-driver) can ask it for newlib's
#include folders; the build itself finds it through PATH.
import json
import os

arm_gcc = os.path.abspath('tools/gcc-arm-none-eabi-10.3-2021.10/bin/arm-none-eabi-gcc')

def one_entry_per_file(target, source, env):
	with open(str(source[0])) as f:
		entries = json.load(f)
	preferred = ['/h7-rtos/', '/rtos/', '/h7/', '/h7-free/', '/free/']
	def rank(entry):
		for i, part in enumerate(preferred):
			if part in entry.get('output', ''):
				return i
		return len(preferred)
	picked = {}
	for entry in sorted(entries, key=rank):
		if entry['command'].startswith('arm-none-eabi-gcc ') and os.path.exists(arm_gcc):
			entry['command'] = arm_gcc + entry['command'][len('arm-none-eabi-gcc'):]
		picked.setdefault(entry['file'], entry)
	with open(str(target[0]), 'w') as f:
		json.dump(sorted(picked.values(), key=lambda e: e['file']), f, indent=1)

db_env = Environment(tools=['default', 'compilation_db'], COMPILATIONDB_USE_ABSPATH=True)
all_commands = db_env.CompilationDatabase('build/compile_commands_all.json')
db_env.Command('compile_commands.json', all_commands, one_entry_per_file)



