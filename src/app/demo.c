/*
 * DEMO=<name> experiments, kept out of the application in main.c. SConstruct defines DEMO_NAME and
 * one DEMO_* macro; the board parts are in src/bsp/<board>/hal_demo.c.
 *
 *   fault_undef, fault_invstate, fault_div0   UsageFault before the scheduler starts
 *   fault_div0_task                           UsageFault inside a task (fault dump shows PSP, task stack)
 *   fpu_tasks                                 two tasks keep different values in S16 across switches
 *   mco2                                      system clock / 8 on PC9, then the normal application
 *   watchdog                                  stop feeding IWDG1 after 10 s; board resets, banner shows IWDG
 *
 * Docs: docs/guides/demos.md (how to build each one and what to expect); src/bsp/h7/startup/startup.md
 *       "Faults" (reading and decoding the fault dump); src/os/rtos/scheduler.md "Testing on the board".
 */

#include "demo.h"
#include "hal_demo.h"
#include "log.h"
#include "rtos.h"
#include <inttypes.h>

#if defined(DEMO_NAME)

#define DEMO_STACK_BYTES	2048	//same as the application tasks: the demo tasks log too
#define DEMO_PRIORITY		1	//below the application tasks

//Warns when the board can't run the chosen demo (a hal_demo_* call returned false).
//unused: some DEMO= builds have no call to it, which would otherwise warn.
static void __attribute__((unused)) report(bool supported)
{
	if(!supported)
	{
		LOG_WRN("demo", "%s is not supported on this board, skipped", DEMO_NAME);
	}
}

#if defined(DEMO_FAULT_DIVIDE_BY_ZERO_IN_TASK)
//Faults on its first run, so the dump shows a task (PSP) frame; the loop only runs on the PC
static void fault_task(void *parameters)
{
	LOG_INF("demo", "dividing by zero in a task");
	report(hal_demo_fault_divide_by_zero());
	while(1)
	{
		rtos_delay_ms(1000);
	}
}
#endif

#if defined(DEMO_WATCHDOG)
#define WATCHDOG_STOP_FEED_MS	10000U

static volatile bool watchdog_feeding = true;

static void watchdog_demo_task(void *parameters)
{
	(void)parameters;
	LOG_INF("demo", "watchdog: feeding for %u ms, then stop (expect IWDG reset)",
			(unsigned)WATCHDOG_STOP_FEED_MS);
	rtos_delay_ms(WATCHDOG_STOP_FEED_MS);
	LOG_WRN("demo", "watchdog: stopped feeding; reset within ~2 s on the board");
	watchdog_feeding = false;
	while(1)
	{
		rtos_delay_ms(1000);
	}
}
#endif

#if defined(DEMO_FPU_TASKS)
#define FPU_REPORT_EVERY	1000	//checks, about one log line per second per task

//offset makes this task's values differ from the other task's
static void fpu_loop(const char *name, uint32_t offset)
{
	for(uint32_t count = 1; ; count++)
	{
		float expected = (float)(count % 100000U + offset);
		if(!hal_demo_fpu_check(expected))
		{
			LOG_ERR("demo", "%s: S16 changed across a context switch (expected %"PRIu32")", name, (uint32_t)expected);
		}
		else if(count % FPU_REPORT_EVERY == 0)
		{
			LOG_INF("demo", "%s: %"PRIu32" checks ok", name, count);
		}
	}
}

//Two tasks with different values, so a switch that loses or swaps S16 is caught by either one
static void fpu_task_a(void *parameters)
{
	fpu_loop("fpu_a", 0);
}

static void fpu_task_b(void *parameters)
{
	fpu_loop("fpu_b", 1000000);
}
#endif

void demo_start(void)
{
	LOG_INF("demo", "running demo %s", DEMO_NAME);
#if defined(DEMO_FAULT_UNDEFINED_INSTRUCTION)
	report(hal_demo_fault_undefined_instruction());
#elif defined(DEMO_FAULT_INVALID_STATE)
	report(hal_demo_fault_invalid_state());
#elif defined(DEMO_FAULT_DIVIDE_BY_ZERO)
	report(hal_demo_fault_divide_by_zero());
#elif defined(DEMO_FAULT_DIVIDE_BY_ZERO_IN_TASK)
	create_task(fault_task, "fault", DEMO_STACK_BYTES, DEMO_PRIORITY);
#elif defined(DEMO_FPU_TASKS)
	create_task(fpu_task_a, "fpu_a", DEMO_STACK_BYTES, DEMO_PRIORITY);
	create_task(fpu_task_b, "fpu_b", DEMO_STACK_BYTES, DEMO_PRIORITY);
#elif defined(DEMO_MCO2_OUTPUT)
	report(hal_demo_mco2_output());
#elif defined(DEMO_WATCHDOG)
	create_task(watchdog_demo_task, "wdg", DEMO_STACK_BYTES, DEMO_PRIORITY);
#endif
}

bool demo_watchdog_feeding(void)
{
#if defined(DEMO_WATCHDOG)
	return watchdog_feeding;
#else
	return true;
#endif
}

#else

//Normal build: no demo
void demo_start(void)
{
}

bool demo_watchdog_feeding(void)
{
	return true;
}

#endif
