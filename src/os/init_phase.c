/*
 * Init-phase gate: create_* / heap for RTOS objects only before run_scheduler().
 * Each backend calls rtos_end_init_phase() as it starts the scheduler.
 */
#include "rtos.h"
#include "log.h"

static bool init_phase = true;

void rtos_end_init_phase(void)
{
	init_phase = false;
}

bool rtos_create_allowed(void)
{
	return init_phase;
}

bool rtos_require_create_allowed(const char *what)
{
	if(init_phase)
	{
		return true;
	}
	LOG_ERR("os", "%s refused: no RTOS object alloc after run_scheduler()", what);
	return false;
}
