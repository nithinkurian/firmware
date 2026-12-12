import os
from Environments import *

#One script for every h7-<os> target; SConstruct passes the names in
Import('board', 'os_name', 'target_name', 'log_out', 'build_info', 'coverage')

env = get_stm32_env()
if coverage == '1':
	append_coverage_flags(env)	#syscalls.o sees COVERAGE; link --coverage -lgcov

#Libraries every image links (built by SConstruct's libs list); bsp and os choose the board and OS
LIBS = ['app', 'services', 'bsp', 'os']
LIBPATH = ['#build/scons/libs/app/${BOARD_NAME}',
		'#build/scons/libs/services/${BOARD_NAME}',
		'#build/scons/libs/bsp/${BOARD_NAME}',
		'#build/scons/libs/os/${OS_NAME}']
LINKER_SCRIPT = 'src/bsp/${BOARD_NAME}/startup/stm32_ls.ld'

env.Append(OS_NAME=os_name)
env.Append(BOARD_NAME=board)
env.Append(TARGET_NAME=target_name)
env.Append(LINKFLAGS='-T ' + LINKER_SCRIPT)
env.Append(CPPPATH=['services/include', 'bsp/include', 'os/include'])
#syscalls.c sends printf to the LOG_OUT driver, whichever it is (no rdimon: semihosting is a driver)
env.Append(LINKFLAGS='--specs=nano.specs')
if coverage == '1':
	#Outside the lib group: libgcov needs the instrumented objects already seen
	env.Append(LINKFLAGS='-lgcov')
env.Append(LINKFLAGS='-Wl,-Map=build/scons/'+'${TARGET_NAME}'+'/firmware.map')
source = 'bsp/${BOARD_NAME}/startup/syscalls.c'
firmware = env.Program('firmware.elf', source, LIBS=LIBS, LIBPATH=LIBPATH)
env.SideEffect('firmware.map', firmware)

env.Command(target='firmware.list',source='firmware.elf', action=['arm-none-eabi-objdump -h -S $SOURCE > $TARGET'])

#OpenOCD answers every semihosting call, and captures SWO, so it must keep running after a load
#for those two; with the UART it can stop and free the ST-LINK. Coverage keeps OpenOCD up
#(same as semi) so coverage dump can BKPT into OpenOCD for host .gcda writes; do NOT enable
#arm semihosting_fileio here — without GDB that leaves the core halted on SYS_OPEN.
conf_dict = {
	'##Semihosting##': 'monitor arm semihosting enable' if (log_out == 'semi' or coverage == '1') else '',
	'##Exit##': 'monitor exit' if (log_out == 'uart' and coverage != '1') else '',
}
env.Substfile('flash.gdb', 'bsp/${BOARD_NAME}/gdb/flash_template.gdb', SUBST_DICT = conf_dict)
env.Substfile('debug.gdb', 'bsp/${BOARD_NAME}/gdb/debug_template.gdb', SUBST_DICT = conf_dict)
#Value() makes SCons rewrite the file when an option changes, though no source did
env.Textfile('build_info.txt', [env.Value('\n'.join(build_info) + '\n')])

env.Depends(firmware, '#' + LINKER_SCRIPT)
for lib, path in zip(LIBS, LIBPATH):
	env.Depends(firmware, path + '/lib' + lib + '.a')
