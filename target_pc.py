import os
from Environments import *

#SConstruct passes the names in
Import('board', 'os_name', 'target_name')

env = get_x86_64_env()

env.Append(OS_NAME=os_name)
env.Append(BOARD_NAME=board)
env.Append(TARGET_NAME=target_name)
env.Append(LINKFLAGS='-Wl,-Map=build/scons/'+'${TARGET_NAME}'+'/firmware.map')

#Libraries the program links (built by SConstruct's libs list); bsp and os choose the board and OS
LIBS = ['app', 'services', 'bsp', 'os']
LIBPATH = ['#build/scons/libs/app/${BOARD_NAME}',
		'#build/scons/libs/services/${BOARD_NAME}',
		'#build/scons/libs/bsp/${BOARD_NAME}',
		'#build/scons/libs/os/${OS_NAME}']

firmware = env.Program('firmware.elf', [], LIBS=LIBS, LIBPATH=LIBPATH)
for lib, path in zip(LIBS, LIBPATH):
	env.Depends(firmware, path + '/lib' + lib + '.a')
env.SideEffect('firmware.map', firmware)
