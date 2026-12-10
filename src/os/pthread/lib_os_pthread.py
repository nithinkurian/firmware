import os
from Environments import *
from KernelSources import kernel_objects

source = []
source.append('task_scheduler.c')

env = get_x86_64_env()
env.Append(CPPPATH=['#src/os/include','#src/os/pthread/include','#src/bsp/include','#src/include'])
source_obj = env.Object(source) + kernel_objects(env)
env.Library('os',source_obj)
