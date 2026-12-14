# SCons script for the custom RTOS library (libos.a for h7-rtos): the scheduler in this folder
# plus the shared kernel objects from src/os/kernel (site_scons/KernelSources.py), compiled with
# the ARM toolchain. Called by SConstruct; built into build/scons/libs/os/rtos.
#
# Docs: src/os/rtos/scheduler.md "Layers"; docs/reference/scons/scons-user.pdf.
import os
from Environments import *
from KernelSources import kernel_objects

paths = ['#src/os/include','#src/os/rtos/include','#src/bsp/include','#src/services/include',
	'#src/os/kernel/include']

env = get_stm32_env()
append_coverage_flags(env)
env.Append(CPPPATH=paths)

#PendSV / FPU context switch uses IT blocks; -fprofile-arcs breaks the assembler there
env_plain = get_stm32_env()
env_plain.Append(CPPPATH=paths)

source_obj = env_plain.Object(['task_scheduler.c']) + kernel_objects(env) + env.Object('init_phase', '#src/os/init_phase.c')
env.Library('os', source_obj)
