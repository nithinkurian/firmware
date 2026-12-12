# Custom RTOS internals

Code: `src/os/rtos/task_scheduler.c` (scheduler, port), `src/os/kernel/` (objects), and the CPU-specific parts in `src/bsp/h7/hal_cpu.c`.
The API (`src/os/include/rtos.h`) is the same on all three backends.

## Layers
| Layer | rtos (board) | pthread (PC) | free (FreeRTOS) |
|---|---|---|---|
| Queues, semaphores, mutexes, notifications, delays, software timers | `src/os/kernel/` | `src/os/kernel/` (same code) | FreeRTOS objects, wrapped in `freertos.c` |
| Port: critical section, wait, wake, current task | `task_scheduler.c`: PRIMASK, TCB states, SysTick timeouts | `task_scheduler.c`: one mutex and one condition variable | n/a |
| Tasks and scheduling | Fixed priorities + round robin, PendSV | Host threads (priorities ignored) | FreeRTOS scheduler |

Each kernel object is written once against the port in `src/os/kernel/include/kernel.h`:
- Kernel state is only touched between `port_enter_critical()` and `port_exit_critical()`.
- A task that has to wait calls `port_wait(object, ticks)` inside the critical section. The port gives the critical section up while the task sleeps, and takes it back before returning.
- Every change to an object calls `port_wake(object)`.
- `port_wait()` may return without the object having changed. Every wait is a loop: check the condition, and wait again for the time that is left (`kernel_wait()`).

On the board, `port_wake()` readies only the tasks waiting on that object. On the PC it broadcasts to every waiting thread and the loops sort it out. Both are correct because of the loop rule.

## Tasks and TCBs
- `user_tasks[MAX_TASKS]` (8 entries) in `task_scheduler.c`. Fixed slots:
  - index 0: idle task (`while(1)`, priority 0). It only runs when nothing else is ready, and must never block.
  - index 1: software timer manager (`timer_manager` in `src/os/kernel/software_timer.c`), priority `RTOS_PRIORITY_MAX` (7).
  - index 2 and up: tasks from `create_task()`.
- `TCB_t` holds:
  - the `kernel_task_t` part (name, priority, notification value), first so a handle can be used as either type
  - the saved PSP
  - the state (ready or blocked)
  - the object waited on, and the wait timeout
  - the stack bounds

## Scheduling
`update_next_task()` (called in PendSV) runs the highest priority ready task. Among equal priorities the search starts after the current task, so they take turns (round robin with 1 ms time slices, because SysTick pends PendSV every tick). The current task keeps the CPU only if no other task of its priority is ready.

`port_wake()` pends PendSV immediately when a woken task outranks the running one. Otherwise the woken task runs at its next turn.

Higher numbers are higher priority, as in FreeRTOS, which uses the same numbers (`configMAX_PRIORITIES` 8, timer task 7; `freertos.c` checks this with `_Static_assert`). The application tasks run at 2, the demo tasks at 1.

There is no priority inheritance. A mutex held by a low priority task can keep a high priority task waiting while medium priority tasks run (priority inversion). FreeRTOS mutexes do inherit.

## Timeouts and the tick wrap
The tick is a 32-bit count of ms that wraps after 49.7 days. A comparison like `wake_tick <= now` is wrong around the wrap. For example, a deadline just past the wrap looks like it was 49 days ago.

Every timeout is stored as a start tick plus a length instead. The time left is `length - (now - start)`, where `now - start` is unsigned and therefore correct across the wrap (`kernel_timeout_left()`). Software timers re-arm with `start += period`, so they don't drift. `test/test_kernel_timeout.c` checks the arithmetic around the wrap and runs in CI.

Blocked tasks with a time limit wait on a sorted timeout list (`src/os/rtos/include/timeout_list.h`), soonest first. `port_wait()` inserts the task, `port_wake()` takes it off again if it is woken early, and `SysTick_Handler` only looks at the head. A tick where nobody wakes costs one comparison, however many tasks are blocked. Inserting walks the list, but that happens once per blocking call, not every tick. Waits with `RTOS_WAIT_FOREVER` aren't on the list at all.

The list is ordered by ticks left (`wake_tick - now`, unsigned), not by the wake tick itself, so it stays correct across the wrap. This works because every entry is always in the future: the tick only moves on by 1, and SysTick takes each entry off on the exact tick it is due. `test/test_timeout_list.c` checks the order, removal and the wrap, and runs in CI.

## Stacks (all in DTCM, `0x20000000`-`0x2001FFFF`)
| Region | Top of stack |
|---|---|
| Scheduler and handlers (MSP) | `0x20020000` |
| Idle task | `0x20020000 - 2K` |
| Timer manager | `0x20020000 - 4K` |
| First user task | `0x20020000 - 6K`, later tasks below it by `stack_size` bytes |

`stack_size` is in **bytes** on every backend (`freertos.c` divides by `sizeof(StackType_t)` for `xTaskCreate`). `main.c` gives each task 2 KB: one `log_write` needs roughly 0.5-1 KB (line buffer, `vsnprintf`, `_write`), and an exception frame with FPU state adds up to 200 bytes more.

When a task is created, its whole stack is filled with `0xA5A5A5A5`:
- `get_task_stack_usage()` counts the words at the bottom that still hold the pattern. Those were never written, and everything above them was used at some point: that is the high-water mark. The `stack` line prints it every 5 s as `used/size (percent)`, for example `rx 1004/2048 (49%)`, and warns above 75%. FreeRTOS finds the same number with `uxTaskGetStackHighWaterMark`; the pthread build prints `not measured`.
- The lowest 8 words are the overflow canary. `update_next_task` checks the outgoing task's canary on every switch and stops with `stack overflow in task <name>` (red LED on) if it was overwritten.

`task_stack_init()` (in `hal_cpu.c`) builds a fake frame so PendSV can "return" into a task that has never run. From high to low address:
- Hardware frame: xPSR = `0x01000000` (Thumb bit set), PC = task function, LR, then R12 and R3-R0 = 0
- Software frame: EXC_RETURN = `0xFFFFFFFD` (thread mode, PSP, no FP frame), then R11-R4 = 0

## Start-up (`run_scheduler`)
1. SysTick and PendSV are set to the lowest priority, `0xF0` (`init_scheduler_exception_priorities`). Neither can preempt the other, and any IRQ preempts both.
2. The idle and timer-manager stacks are built.
3. MSP is moved to `0x20020000` (`init_scheduler_stack`). Before this it is `0x24080000` from the vector table.
4. `switch_sp_to_psp`: PSP = the current task's saved PSP, CONTROL = 2 and an `ISB`, so thread mode uses PSP from here on.
5. SysTick starts at 1 kHz from `SystemCoreClock` (`init_systick_timer`). This is last because a tick before step 4 would run PendSV with PSP = 0.
6. The task in slot 1 (the timer manager) is called directly as a normal function, not through an exception return. It finds no timers, waits, and PendSV switches to the highest priority user task.

## Context switch
- `SysTick_Handler`: tick++, readies tasks whose wait timed out, then pends PendSV.
- `port_wait()` marks the task blocked and pends PendSV.
- `PendSV_Handler` (naked):
  1. `MRS R0, PSP`. If EXC_RETURN bit 4 is clear, the task used the FPU and the hardware stacked an extended frame (S0-S15, FPSCR), so `VSTMDB R0!, {S16-S31}` saves the rest.
  2. `STMDB R0!, {R4-R11, LR}` saves the integer registers and the task's own EXC_RETURN.
  3. `save_psp_value`, then `update_next_task`, then `get_psp_value`.
  4. `LDMIA R0!, {R4-R11, LR}`, then `VLDMIA R0!, {S16-S31}` if the next task's EXC_RETURN has an FP frame, then `MSR PSP, R0` and `BX LR`. The hardware restores R0-R3, R12, LR, PC and xPSR, plus S0-S15 and FPSCR for an FP frame.
- EXC_RETURN is saved per task because it differs between tasks that have and haven't used the FPU. Returning to a task with another task's EXC_RETURN unstacks the wrong frame size.
- With lazy stacking (on by default), the `VSTMDB` itself triggers the deferred save of S0-S15 into the space the hardware reserved.

## Critical sections
`disable_interrupt()` sets PRIMASK (`cpsid i`) and increments a nesting count. `enable_interrupt()` clears PRIMASK only when the count returns to 0, so nested critical sections are safe.

PendSV can't run while PRIMASK is set. So `port_wait()` pends PendSV, then calls `enable_interrupt()`: the switch happens right there, and the task continues on the next line once it is ready again. This only works at nesting depth 1, so `port_wait()` stops with an error when called inside another critical section, before `run_scheduler()`, or from the idle task.

On FreeRTOS, nothing in this repository calls `disable_interrupt()`. The objects use FreeRTOS's own critical sections (BASEPRI), and the UART driver saves and restores PRIMASK around its ring buffer updates.

## Testing on the board
- `./build.sh DEMO=fpu_tasks`: two tasks hold different values in S16 across a 1 ms delay, thousands of times, and log every 1000 checks (or an error on a mismatch).
- `./build.sh DEMO=fault_div0_task`: divide by zero in a demo task, so the UsageFault dump comes from PSP.

## Known limitations (good exercises)
- The idle task spins instead of sleeping with WFI (see [the roadmap](../../../docs/roadmap.md#idle-task-sleeps-with-wfi)).
- No priority inheritance for mutexes.
- Kernel objects can't be used from interrupt handlers: there are no `...FromISR` variants.