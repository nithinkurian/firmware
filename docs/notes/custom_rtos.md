# Custom RTOS internals

Code: `src/os/rtos/`, with the CPU-specific parts in `src/bsp/h7/hal_cpu.c`.
The same API (`src/os/include/rtos.h`) is implemented by `src/os/free/freertos.c` and `src/os/pthread/`, so the three can be compared function by function.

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

`stack_size` is in **bytes** on every backend (`freertos.c` divides by `sizeof(StackType_t)` for `xTaskCreate`). `main.c` gives each task 2 KB: one `log_write` needs roughly 0.5-1 KB (line buffer, `vsnprintf`, `_write`) and an exception frame with FPU state adds up to 200 bytes more. With the earlier 760 bytes the tasks overflowed into the neighbouring stack, corrupting its saved context and faulting later with an invalid EXC_RETURN.

The lowest 8 words of every stack hold a canary (`0xDEADBEEF`). `update_next_task` checks the outgoing task's canary on every switch and stops with `stack overflow in task slot N` (red LED on) if it was overwritten.

`task_stack_init()` (in `hal_cpu.c`) builds a fake frame so PendSV can "return" into a task that has never run. From high to low address:
- Hardware frame: xPSR = `0x01000000` (Thumb bit set), PC = task function, LR, then R12 and R3-R0 = 0
- Software frame: EXC_RETURN = `0xFFFFFFFD` (thread mode, PSP, no FP frame), then R11-R4 = 0

## Start-up (`run_scheduler`)
1. SysTick and PendSV set to the lowest priority, `0xF0` (`init_scheduler_exception_priorities`). Neither can preempt the other, and any IRQ preempts both.
2. Build the idle and timer-manager stacks.
3. MSP is moved to `0x20020000` (`init_scheduler_stack`). Before this it is `0x24080000` from the vector table.
4. `switch_sp_to_psp`: PSP = the current task's saved PSP, CONTROL = 2 and an `ISB`, so thread mode uses PSP from here on.
5. SysTick starts at 1 kHz from the 64 MHz HSI (`init_systick_timer`). This is last because a tick before step 4 would run PendSV with PSP = 0.
6. The task in slot 1 (the timer manager) is called directly as a normal function. It doesn't start through an exception return.

## Context switch
- `SysTick_Handler`: tick++, `unblock_tasks()`, then pend PendSV.
- Blocking calls (delay, queue, notification, semaphore) mark the task blocked and call `schedule()`, which also pends PendSV.
- `PendSV_Handler` (naked):
  1. `MRS R0, PSP`. If EXC_RETURN bit 4 is clear, the task used the FPU and the hardware stacked an extended frame (S0-S15, FPSCR), so `VSTMDB R0!, {S16-S31}` saves the rest.
  2. `STMDB R0!, {R4-R11, LR}` saves the integer registers and the task's own EXC_RETURN.
  3. `save_psp_value`, then `update_next_task` (next ready task, round robin, idle if none), then `get_psp_value`.
  4. `LDMIA R0!, {R4-R11, LR}`, then `VLDMIA R0!, {S16-S31}` if the next task's EXC_RETURN has an FP frame, then `MSR PSP, R0` and `BX LR`. The hardware restores R0-R3, R12, LR, PC and xPSR, plus S0-S15 and FPSCR for an FP frame.
- EXC_RETURN is saved per task because it differs between tasks that have and haven't used the FPU. Returning to a task with another task's EXC_RETURN unstacks the wrong frame size.
- With lazy stacking (on by default), the `VSTMDB` itself triggers the deferred save of S0-S15 into the space the hardware reserved.
- `unblock_tasks()` makes a task ready when its tick has passed, a notification is pending, or the queue it waits on is no longer full or empty. The timer manager is woken when `timer_modified` is set.

## Critical sections
`disable_interrupt()` sets PRIMASK (`cpsid i`) and increments a nesting count. `enable_interrupt()` clears PRIMASK only when the count returns to 0, so nested critical sections are safe.
A task must not block inside a critical section: `schedule()` only pends PendSV, and PendSV can't run until PRIMASK is cleared. For that reason `notify_task_wait()` leaves its critical section around `rtos_delay_ms()`. A notification arriving in that gap is still seen, because `unblock_tasks()` wakes the task on the next tick.

## Testing on the board
- `./build.sh DEMO=fpu_tasks`: two tasks hold different values in S16 across a delay and print `FPU ... ok` or `MISMATCH`.
- `./build.sh DEMO=fault_div0_task`: divide by zero inside `led_blink_task`, so the UsageFault dump comes from PSP.

## Known limitations (good exercises)
- **Tick wrap.** `block_count <= tick` comparisons break when the 32-bit tick wraps, after about 49.7 days at 1 kHz.
- **Task priorities and stack overflow checks** are not implemented.
- **No locking in queues and semaphores.** `queue.c` and `semaphore.c` don't use critical sections; that's only safe because nothing calls them from an ISR.
