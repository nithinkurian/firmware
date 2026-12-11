import os
from Environments import *

#One script for every h7-<os> target; SConstruct passes the names in
Import('board', 'os_name', 'target_name')

env_list = []
env_normal = get_stm32_env()
env_normal.Append(SEMI_HOSTING=False)
env_list.append(env_normal)

env_semi = get_stm32_env()
env_semi.Append(SEMI_HOSTING=True)
env_list.append(env_semi)

#Libraries every image links (built by SConstruct's libs list); bsp and os choose the board and OS
LIBS = ['app', 'services', 'bsp', 'os']
LIBPATH = ['#build/scons/libs/app/${BOARD_NAME}',
		'#build/scons/libs/services/${BOARD_NAME}',
		'#build/scons/libs/bsp/${BOARD_NAME}',
		'#build/scons/libs/os/${OS_NAME}']
LINKER_SCRIPT = 'src/bsp/${BOARD_NAME}/startup/stm32_ls.ld'

for env in env_list:
	env.Append(OS_NAME=os_name)
	env.Append(BOARD_NAME=board)
	env.Append(TARGET_NAME=target_name)
	env.Append(LINKFLAGS='-T ' + LINKER_SCRIPT)
	env.Append(CPPPATH=['services/include', 'bsp/include', 'os/include'])
	if env['SEMI_HOSTING'] == True:
		#rdimon's system calls send stdout to the debugger instead of syscalls.c's UART ones
		env.Append(LINKFLAGS='--specs=rdimon.specs')
		env.Append(LINKFLAGS='-Wl,-Map=build/scons/'+'${TARGET_NAME}'+'/firmware_semi.map')
		firmware = env.Program('firmware_semi.elf', [], LIBS=LIBS, LIBPATH=LIBPATH)
		env.SideEffect('firmware_semi.map', firmware)

		env.Command(target='firmware_semi.list',source='firmware_semi.elf', action=['arm-none-eabi-objdump -h -S $SOURCE > $TARGET'])

		conf_dict = {'##Semihosting##': 'monitor arm semihosting enable', '##Exit##': ''}
		env.Substfile('flash_semi.gdb', 'bsp/${BOARD_NAME}/gdb/flash_template.gdb', SUBST_DICT = conf_dict)
		env.Substfile('debug_semi.gdb', 'bsp/${BOARD_NAME}/gdb/debug_template.gdb', SUBST_DICT = conf_dict)
	else:
		env.Append(LINKFLAGS='--specs=nano.specs')
		env.Append(LINKFLAGS='-Wl,-Map=build/scons/'+'${TARGET_NAME}'+'/firmware.map')
		source = 'bsp/${BOARD_NAME}/startup/syscalls.c'
		firmware = env.Program('firmware.elf', source, LIBS=LIBS, LIBPATH=LIBPATH)
		env.SideEffect('firmware.map', firmware)

		env.Command(target='firmware.list',source='firmware.elf', action=['arm-none-eabi-objdump -h -S $SOURCE > $TARGET'])

		conf_dict = {'##Semihosting##': '', '##Exit##': 'monitor exit'}
		env.Substfile('flash.gdb', 'bsp/${BOARD_NAME}/gdb/flash_template.gdb', SUBST_DICT = conf_dict)
		env.Substfile('debug.gdb', 'bsp/${BOARD_NAME}/gdb/debug_template.gdb', SUBST_DICT = conf_dict)

	env.Depends(firmware, '#' + LINKER_SCRIPT)
	for lib, path in zip(LIBS, LIBPATH):
		env.Depends(firmware, path + '/lib' + lib + '.a')
