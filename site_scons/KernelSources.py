#Shared kernel objects (see src/os/kernel/include/kernel.h), compiled into the os library of every backend that
#implements the kernel port (rtos, pthread). Called from those backends' lib_os_*.py.
kernel_files = ['queue.c', 'semaphore.c', 'mutex.c', 'notification.c', 'delay.c', 'software_timer.c', 'task.c']

def kernel_objects(env):
	env.Append(CPPPATH=['#src/os/kernel/include'])
	#Explicit targets keep the objects in this backend's variant dir; the same source is built
	#once per backend, with that backend's compiler
	return [env.Object('kernel_' + f[:-2], '#src/os/kernel/' + f) for f in kernel_files]
