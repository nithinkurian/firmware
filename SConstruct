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

#DEMO=<name> on the command line selects an experiment in src/app/demo.c
demos = {
	'none':           None,
	'fault_undef':    'DEMO_FAULT_UNDEFINED_INSTRUCTION',
	'fault_invstate': 'DEMO_FAULT_INVALID_STATE',
	'fault_div0':     'DEMO_FAULT_DIVIDE_BY_ZERO',
	'fault_div0_task':'DEMO_FAULT_DIVIDE_BY_ZERO_IN_TASK',
	'fpu_tasks':      'DEMO_FPU_TASKS',
	'mco2':           'DEMO_MCO2_OUTPUT',
	'watchdog':       'DEMO_WATCHDOG',
}
demo = ARGUMENTS.get('DEMO', 'none')
if demo not in demos:
	print('Unknown DEMO=' + demo + ', choose one of: ' + ', '.join(demos))
	Exit(2)
#LOG=err|wrn|inf|dbg sets the log level, COLOUR=0 turns off ANSI colours (see src/services/include/log.h)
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

#LOG_OUT=uart|semi|swo|cdc picks the driver log lines and printf go to (src/services/log_output.c).
#On the PC all of them write to stdout. cdc = Nucleo CN13 user USB CDC ACM (TinyUSB).
log_outputs = {'uart': 'LOG_OUT_UART', 'semi': 'LOG_OUT_SEMI', 'swo': 'LOG_OUT_SWO', 'cdc': 'LOG_OUT_CDC'}
log_out = ARGUMENTS.get('LOG_OUT', 'uart')
if log_out not in log_outputs:
	print('Unknown LOG_OUT=' + log_out + ', choose one of: ' + ', '.join(log_outputs))
	Exit(2)

#BAUD=<bit/s> is the console UART's baud rate (src/services/log_output.c, LOG_OUT=uart), up to what
#the firmware (drv/hal_usart.h) and scripts/uart.py can do. ./build.sh uart --baud must match; the
#GUI passes it. baud_untested: above the 2 Mbit/s the MB1137's ST-LINK/V2-1 USB-serial bridge is
#known to carry; they build with a warning, to try on the board or with another adapter on the pins.
baud_rates = ['9600', '19200', '38400', '57600', '115200', '230400', '460800', '921600',
		'1000000', '2000000', '3000000', '4000000']
baud_untested = ['3000000', '4000000']
baud_default = '115200'
baud = ARGUMENTS.get('BAUD', baud_default)
if baud not in baud_rates:
	print('Unknown BAUD=' + baud + ', choose one of: ' + ', '.join(baud_rates))
	Exit(2)
if baud in baud_untested:
	print('warning: BAUD=' + baud + ' is above the 2 Mbit/s the ST-LINK/V2-1 virtual COM port is known '
		'to carry; the console may show nothing or garbage')

#UART_DMA=1|0: the console UART transmits and receives by DMA (1) or with its FIFO interrupts (0),
#see src/bsp/h7/dma.md; board only, the PC ignores it
uart_dma_values = ['1', '0']
uart_dma = ARGUMENTS.get('UART_DMA', '1')
if uart_dma not in uart_dma_values:
	print('Unknown UART_DMA=' + uart_dma + ', choose one of: ' + ', '.join(uart_dma_values))
	Exit(2)

#COVERAGE=1: gcov on the PC build and on h7 (not FreeRTOS sources); dump with shell "coverage"
#via semihosting .gcda on the board; see docs/guides/coverage.md
coverage_values = ['0', '1']
coverage = ARGUMENTS.get('COVERAGE', '0')
if coverage not in coverage_values:
	print('Unknown COVERAGE=' + coverage + ', choose one of: ' + ', '.join(coverage_values))
	Exit(2)

#Defines for the app and services libraries only (main.c, demo.c, log.c...)
app_defines = ['LOG_LEVEL=' + str(log_levels[log]), 'LOG_COLOUR=' + ('0' if colour == '0' else '1'),
		log_outputs[log_out], 'CONSOLE_BAUD=' + baud + 'U', 'CONSOLE_DMA=' + uart_dma]
if demos[demo]:
	app_defines.append(demos[demo])
	app_defines.append('DEMO_NAME=\\"' + demo + '\\"')
#Git revision for the boot banner; "-dirty" means uncommitted changes were built
try:
	git_rev = subprocess.check_output(['git', 'describe', '--always', '--dirty'], stderr=subprocess.DEVNULL, text=True).strip()
except (OSError, subprocess.CalledProcessError):
	git_rev = 'unknown'
app_defines.append('GIT_REV=\\"' + git_rev + '\\"')
Export('app_defines')

#CLOCK=pll400|hsi selects the board's system clock (src/bsp/h7/hal_clock.c), board libraries only
clocks = {'hsi': 'CLOCK_HSI', 'pll400': 'CLOCK_PLL400'}
clock = ARGUMENTS.get('CLOCK', 'pll400')
if clock not in clocks:
	print('Unknown CLOCK=' + clock + ', choose one of: ' + ', '.join(clocks))
	Exit(2)
bsp_defines = [clocks[clock]]
Export('bsp_defines')

#Written next to each image as build_info.txt: run.sh checks that 'semi' and 'swo' get an image
#built for them, the swo console needs the clock, uart --decode <target> takes the baud rate
build_info = ['LOG_OUT=' + log_out, 'CLOCK=' + clock, 'BAUD=' + baud, 'UART_DMA=' + uart_dma,
		'COVERAGE=' + coverage]

for target_name, board, os_name in fw_targets:
	Alias(target_name, 'build/scons/'+target_name+'/')
	SConscript('target_'+board+'.py',
		variant_dir='build/scons/'+target_name+'/',
		src_dir='src', duplicate=False,
		exports={'board': board, 'os_name': os_name, 'target_name': target_name,
			'log_out': log_out, 'build_info': build_info, 'coverage': coverage})

run_script = Install('build/scons', 'run.sh')
AddPostAction(run_script, Chmod('$TARGET', 0o755))

Alias('libs', 'build/scons/libs/')

#Each lib is built by its script into build/scons/libs/<lib>/<lib_type>. Board-independent
#libraries (app, services) have one script for every board; lib_type picks the compiler.
#Board and OS libraries have one script per variant (lib_<lib>_<lib_type>.py).
libs = [
	{"src_dir":"src/app",        "lib":"app",      "lib_type":"pc",      "script":"lib_app.py"},
	{"src_dir":"src/app",        "lib":"app",      "lib_type":"h7",      "script":"lib_app.py"},
	{"src_dir":"src/services",   "lib":"services", "lib_type":"pc",      "script":"lib_services.py"},
	{"src_dir":"src/services",   "lib":"services", "lib_type":"h7",      "script":"lib_services.py"},
	{"src_dir":"src/bsp/pc",     "lib":"bsp",      "lib_type":"pc",      "script":"lib_bsp_pc.py"},
	{"src_dir":"src/bsp/h7",     "lib":"bsp",      "lib_type":"h7",      "script":"lib_bsp_h7.py"},
	{"src_dir":"src/os/pthread", "lib":"os",       "lib_type":"pthread", "script":"lib_os_pthread.py"},
	{"src_dir":"src/os/free",    "lib":"os",       "lib_type":"free",    "script":"lib_os_free.py"},
	{"src_dir":"src/os/rtos",    "lib":"os",       "lib_type":"rtos",    "script":"lib_os_rtos.py"},
]

for lib in libs:
	SConscript(lib['src_dir']+'/'+lib['script'],
		variant_dir='build/scons/libs/'+lib['lib']+'/'+lib['lib_type'],
		src_dir=lib['src_dir'], duplicate=False,
		exports={'lib_type': lib['lib_type']})

#compile_commands.json in the top folder, for clangd (go to definition, errors as you type).
#SCons records every compile in build/compile_commands_all.json; some files are compiled more than
#once (src/app and src/services for pc and h7, src/os/kernel for rtos and pthread, syscalls.c per h7 target), and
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

#Both steps run on every build (the database is always rewritten), so they don't print a line:
#build.sh's summary says whether anything was really rebuilt
db_env = Environment(tools=['default', 'compilation_db'], COMPILATIONDB_USE_ABSPATH=True,
	PRINT_CMD_LINE_FUNC=lambda s, target, source, env: None)
all_commands = db_env.CompilationDatabase('build/compile_commands_all.json')
db_env.Command('compile_commands.json', all_commands, one_entry_per_file)



