# Custom RTOS internals

Code: `src/os/custom_rtos/`, with the CPU-specific parts in `src/bsp/stm32h743_nucleo/hal_cpu.c`.
The same API (`src/os/include/rtos.h`) is implemented by `src/os/freertos/freertos.c` and `src/os/x86_pthread/`, so the three can be compared function by function.

## Tasks and TCBs
- `user_tasks[MAX_TASKS]` (5 entries) in `task_scheduler.c`. Fixed slots:
  - index 0: idle task (`while(1)`), only runs when nothing else is ready
  - index 1: software timer manager (`timer_manager` in `software_timer.c`)
  - index 2 and up: tasks from `create_task()`
- `TCB_t` holds the saved PSP, the wake-up tick (`block_count`), the state (ready or blocked), the notification value and status, and the queue being waited on.
- `create_task()` ignores `priority`. Scheduling is plain round robin.

## Stacks (all in DTCM, `0x20000000`-`0x2001FFFF`)
| Region | Top of stack |
|---|---|
| Scheduler and handlers (MSP) | `0x20020000` |
| Idle task | `0x20020000 - 1K` |
| Timer manager | `0x20020000 - 2K` |
| First user task | `0x20020000 - 3K`, later tasks below it by `stack_size` bytes |

`stack_size` is in **bytes** here. FreeRTOS `xTaskCreate` takes **words**, so the same `760` in `main.c` gives each task 760 bytes on the custom RTOS and 3040 bytes on FreeRTOS.

`task_stack_init()` (in `hal_cpu.c`) builds a fake exception frame so PendSV can "return" into a task that has never run:
- xPSR = `0x01000000` (Thumb bit set)
- PC = task function
- LR = `0xFFFFFFFD` (EXC_RETURN: thread mode, PSP, no FP frame)
- R0-R3, R12 and R4-R11 = 0

## Start-up (`run_scheduler`)
1. SysTick at 1 kHz from the 64 MHz HSI (`init_systick_timer`).
2. Build the idle and timer-manager stacks.
3. MSP is moved to `0x20020000` (`init_scheduler_stack`). Before this it is `0x24080000` from the vector table.
4. `switch_sp_to_psp`: PSP = the current task's saved PSP, then CONTROL = 2, so thread mode uses PSP from here on.
5. The task in slot 1 (the timer manager) is called directly as a normal function. It doesn't start through an exception return.

## Context switch
- `SysTick_Handler`: tick++, `unblock_tasks()`, then pend PendSV.
- Blocking calls (delay, queue, notification, semaphore) mark the task blocked and call `schedule()`, which also pends PendSV.
- `PendSV_Handler` (naked):
  1. `MRS R0, PSP`, then `STMDB R0!, {R4-R11}` pushes the software-saved half of the context.
  2. `save_psp_value`, then `update_next_task` (next ready task, round robin, idle if none), then `get_psp_value`.
  3. `LDMIA R0!, {R4-R11}`, `MSR PSP, R0`, then `BX LR`. The hardware restores R0-R3, R12, LR, PC and xPSR.
- `unblock_tasks()` makes a task ready when its tick has passed, a notification is pending, or the queue it waits on is no longer full or empty. The timer manager is woken when `timer_modified` is set.

## Known limitations (good exercises)
- **No FPU context.** Code is built with `-mfloat-abi=hard`, but PendSV doesn't save S16-S31. If two tasks use floating point, they can corrupt each other's registers.
- **No exception priorities set.** SysTick and PendSV both stay at the reset priority (0), so PendSV doesn't run strictly last, as it would in a classic RTOS design.
- **Tick wrap.** `block_count <= tick` comparisons break when the 32-bit tick wraps, after about 49.7 days at 1 kHz.
- **Interrupt masking.** `disable_interrupt()`/`enable_interrupt()` write PRIMASK without saving the previous value, so nested critical sections re-enable interrupts too early.
- **Priorities and stack overflow checks** are not implemented.
