/*
 * Functions FreeRTOS calls back into the application, enabled in FreeRTOSConfig.h:
 *   vApplicationMallocFailedHook     configUSE_MALLOC_FAILED_HOOK: pvPortMalloc (heap_4) ran out
 *   vApplicationStackOverflowHook    configCHECK_FOR_STACK_OVERFLOW 2: a task's stack end pattern
 *                                    was overwritten (checked on every switch-out)
 *   vApplicationGet*TaskMemory       configSUPPORT_STATIC_ALLOCATION: static memory for the idle
 *                                    and timer tasks, so they don't come from the heap
 * Both error hooks log and stop like kernel_fatal() does on the other backends (red LED on).
 *
 * Docs: https://www.freertos.org/a00016.html (hook functions), https://www.freertos.org/Stacks-and-stack-overflow-checking.html
 */

#include "log.h"
#include "hal_cpu.h"
#include "FreeRTOS.h"
#include "task.h"

void vApplicationMallocFailedHook( void )
{
	LOG_ERR("os", "FreeRTOS malloc failed");
	cpu_halt();
}

void vApplicationStackOverflowHook( TaskHandle_t xTask, char *pcTaskName )
{

	LOG_ERR("os", "FreeRTOS stack overflow in task %s", pcTaskName);
	cpu_halt();
}

/* configSUPPORT_STATIC_ALLOCATION is set to 1, so the application must provide an
   implementation of vApplicationGetIdleTaskMemory() to provide the memory that is
   used by the Idle task. */
void vApplicationGetIdleTaskMemory( StaticTask_t **ppxIdleTaskTCBBuffer,
                                    StackType_t **ppxIdleTaskStackBuffer,
                                    uint32_t *pulIdleTaskStackSize )
{
    /* If the buffers to be provided to the Idle task are declared inside this
       function then they must be declared static - otherwise they will be allocated on
       the stack and so not exists after this function exits. */
    static StaticTask_t xIdleTaskTCB;
    static StackType_t uxIdleTaskStack[ configMINIMAL_STACK_SIZE ];

    /* Pass out a pointer to the StaticTask_t structure in which the Idle task's
       state will be stored. */
    *ppxIdleTaskTCBBuffer = &xIdleTaskTCB;

    /* Pass out the array that will be used as the Idle task's stack. */
    *ppxIdleTaskStackBuffer = uxIdleTaskStack;

    /* Pass out the size of the array pointed to by *ppxIdleTaskStackBuffer.
       Note that, as the array is necessarily of type StackType_t,
       configMINIMAL_STACK_SIZE is specified in words, not bytes. */
    *pulIdleTaskStackSize = configMINIMAL_STACK_SIZE;
}

/*-----------------------------------------------------------*/

/* configSUPPORT_STATIC_ALLOCATION and configUSE_TIMERS are both set to 1, so the
   application must provide an implementation of vApplicationGetTimerTaskMemory()
   to provide the memory that is used by the Timer service task. */
void vApplicationGetTimerTaskMemory( StaticTask_t **ppxTimerTaskTCBBuffer,
                                     StackType_t **ppxTimerTaskStackBuffer,
                                     uint32_t *pulTimerTaskStackSize )
{
    /* If the buffers to be provided to the Timer task are declared inside this
       function then they must be declared static - otherwise they will be allocated on
       the stack and so not exists after this function exits. */
    static StaticTask_t xTimerTaskTCB;
    static StackType_t uxTimerTaskStack[ configTIMER_TASK_STACK_DEPTH ];

    /* Pass out a pointer to the StaticTask_t structure in which the Timer
       task's state will be stored. */
    *ppxTimerTaskTCBBuffer = &xTimerTaskTCB;

    /* Pass out the array that will be used as the Timer task's stack. */
    *ppxTimerTaskStackBuffer = uxTimerTaskStack;

    /* Pass out the size of the array pointed to by *ppxTimerTaskStackBuffer.
       Note that, as the array is necessarily of type StackType_t,
      configTIMER_TASK_STACK_DEPTH is specified in words, not bytes. */
    *pulTimerTaskStackSize = configTIMER_TASK_STACK_DEPTH;
}
