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

#DEMO=<name> on the command line selects a startup experiment in main.c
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
log = ARGUMENTS.get('LOG', 'inf')
if log not in log_levels:
	print('Unknown LOG=' + log + ', choose one of: ' + ', '.join(log_levels))
	Exit(2)
colour = ARGUMENTS.get('COLOUR', '1')

#Defines for the common library only (main.c, log.c)
common_defines = ['LOG_LEVEL=' + str(log_levels[log]), 'LOG_COLOUR=' + ('0' if colour == '0' else '1')]
if demos[demo]:
	common_defines.append(demos[demo])
#Git revision for the boot banner; "-dirty" means uncommitted changes were built
try:
	git_rev = subprocess.check_output(['git', 'describe', '--always', '--dirty'], stderr=subprocess.DEVNULL, text=True).strip()
except (OSError, subprocess.CalledProcessError):
	git_rev = 'unknown'
common_defines.append('GIT_REV=\\"' + git_rev + '\\"')
Export('common_defines')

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



