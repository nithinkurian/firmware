/*
 * Small task helpers that are the same for every backend that uses the kernel objects.
 */

#include "kernel.h"
#include "hal_cpu.h"
#include "log.h"

const char *get_task_name(taskhandle_t task)
{
	return kernel_task(task)->name;
}

void kernel_fatal(const char *what)
{
	LOG_ERR("kernel", "%s", what);
	cpu_halt();
}
