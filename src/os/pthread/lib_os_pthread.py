# SCons script for the pthread backend library (libos.a for pc): the scheduler in this folder
# plus the shared kernel objects from src/os/kernel (site_scons/KernelSources.py), compiled with
# the host compiler. Called by SConstruct; built into build/scons/libs/os/pthread.
#
# Docs: docs/design/custom_rtos.md "Layers"; docs/reference/scons/scons-user.pdf.
import os
from Environments import *
from KernelSources import kernel_objects

source = []
source.append('task_scheduler.c')

env = get_x86_64_env()
env.Append(CPPPATH=['#src/os/include','#src/os/pthread/include','#src/bsp/include','#src/services/include'])
source_obj = env.Object(source) + kernel_objects(env)
env.Library('os',source_obj)
