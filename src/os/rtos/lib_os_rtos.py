# SCons script for the custom RTOS library (libos.a for h7-rtos): the scheduler in this folder
# plus the shared kernel objects from src/os/kernel (site_scons/KernelSources.py), compiled with
# the ARM toolchain. Called by SConstruct; built into build/scons/libs/os/rtos.
#
# Docs: docs/design/custom_rtos.md "Layers"; docs/reference/scons/scons-user.pdf.
import os
from Environments import *
from KernelSources import kernel_objects

source = []
source.append('task_scheduler.c')

env = get_stm32_env()
env.Append(CPPPATH=['#src/os/include','#src/os/rtos/include','#src/bsp/include','#src/services/include'])
source_obj = env.Object(source) + kernel_objects(env)
env.Library('os',source_obj)
