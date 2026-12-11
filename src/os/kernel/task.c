/*
 * Small task helpers that are the same for every backend that uses the kernel objects:
 * get_task_name() (rtos.h) and kernel_fatal() (kernel.h). Task creation and scheduling are per
 * backend, in src/os/rtos/task_scheduler.c and src/os/pthread/task_scheduler.c.
 *
 * Docs: docs/design/custom_rtos.md "Tasks and TCBs".
 */

#include "kernel.h"
#include "hal_cpu.h"
#include "log.h"

//Works for both backends because kernel_task_t is the first member of their TCB
const char *get_task_name(taskhandle_t task)
{
	return kernel_task(task)->name;
}

//Misuse of the API is a bug, not a run-time condition: stop where it happened (red LED on,
//the line names the call) instead of returning an error nobody checks
void kernel_fatal(const char *what)
{
	LOG_ERR("kernel", "%s", what);
	cpu_halt();
}
