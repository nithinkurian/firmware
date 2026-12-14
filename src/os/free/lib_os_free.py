# SCons script for the FreeRTOS library (libos.a for h7-free): the upstream kernel files, the
# heap_4 allocator, the Cortex-M7 r0p1 port, and this project's wrapper (freertos.c) and hooks.
# Does not use src/os/kernel. Called by SConstruct; built into build/scons/libs/os/free.
#
# Docs: README.md in this folder (upstream); https://www.freertos.org/a00111.html (heap_1..5);
#       docs/reference/scons/scons-user.pdf.
import os
from Environments import *

source = []
source.append('croutine.c')
source.append('event_groups.c')
source.append('list.c')
source.append('queue.c')
source.append('stream_buffer.c')
source.append('tasks.c')
source.append('timers.c')
source.append('portable/MemMang/heap_4.c')
source.append('portable/GCC/ARM_CM7/r0p1/port.c')

source.append('freertos.c')
source.append('freertos_hook.c')

env = get_stm32_env()
#env.Append(CPPPATH=['#src/services/include','#src/bsp/include', '#src/os/include', 'os/${OS_NAME}/include', 'os/${OS_NAME}/portable/GCC/ARM_CM7/r0p1', 'os/${OS_NAME}'])
env.Append(CPPPATH=['include','.','portable/GCC/ARM_CM7/r0p1','#src/bsp/include','#src/os/include','#src/services/include'])
source_obj = env.Object(source) + env.Object('init_phase', '#src/os/init_phase.c')
env.Library('os',source_obj)