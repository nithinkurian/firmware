# Reading the source

This guide walks through `src/` in the order the code runs. Every file also has a header comment saying what it is for, and the functions are commented where something isn't obvious from the code. Read this guide first, then follow the links into the files.

## Folders

```text
src/
  app/              the application: main() and its tasks, DEMO= experiments, status report;
                    the same on every target (headers in app/include)
  services/         used by every layer: logging, LEDs, the log output (LOG_OUT driver choice),
                    the driver lifecycle (driver.c)
                    (headers in services/include)
  os/
    include/rtos.h  the RTOS API the application calls; every backend implements all of it
    kernel/         queues, semaphores, mutexes, notifications, delays, software timers,
                    shared by the custom RTOS and pthread backends (include/kernel.h = the port)
    rtos/           custom RTOS: scheduler, context switch, the port for the board
    pthread/        PC backend: host threads, the port with a mutex + condition variable
    free/           FreeRTOS kernel (upstream files) + freertos.c, the wrapper to rtos.h
  bsp/
    include/drv/hal_*.h  drivers (driver.h lifecycle): UART, semihosting, SWO, GPIO
    include/hal_*.h      HAL services, plain functions: CPU, clock, board, processor faults, demo
    h7/             STM32H743 Nucleo-144
      drv/          this board's drivers
      hal_*.c       this board's HAL services
      gpio_pins.c   pin setup shared by the drivers and hal_demo.c: no state, no lifecycle
      include/      register definitions: stm32h743xx.h (the chip), cortexm7.h (the core)
      startup/      vector table and Reset_Handler, newlib syscalls, linker script
      gdb/          flash/debug templates, turned into build/scons/<target>/*.gdb by the build
    pc/             the same HAL for the PC: prints instead of LEDs, stdout instead of the UART,
                    semihosting and SWO
```

Every layer only calls the layer below it through its header:

```text
app/main.c ──> rtos.h ──> os/<backend>/ ──> hal_cpu.h ──> bsp/<board>/
       └────────> led.h, log.h ──> log_output.h ──> drv/hal_usart.h | drv/hal_semihosting.h | drv/hal_swo.h ──> bsp/<board>/
                  led.h ──> drv/hal_gpio.h ──> bsp/<board>/
```

Which backend and board get linked is decided by the target (`h7-rtos`, `h7-free`, `pc`) in `SConstruct`. No `#ifdef` in the application chooses between them. The log output is the one build-time choice inside the code: `LOG_OUT=` sets a define that only `services/log_output.c` reads.

## 1. From reset to main() (board only)

| Step | Where | What happens |
|---|---|---|
| 1 | hardware | The core reads two words from `0x08000000`: the initial MSP (`vectors[0]` = end of AXI SRAM) and the reset handler address (`vectors[1]`). |
| 2 | `bsp/h7/startup/stm32_startup.c` `Reset_Handler` | Calls `SystemInit`: enables the FPU (CPACR), sets safe flash wait states, puts the clocks back to their reset state. |
| 3 | same | Copies `.data` (initialised globals) from flash to SRAM and zeroes `.bss`. The linker script `stm32_ls.ld` defines where those are (`_sdata`, `_la_data`, `_sbss`, ...). |
| 4 | same | Calls `__libc_init_array` (newlib constructors), then `main()`. |

On the PC, the host OS loads the program and calls `main()` directly.

## 2. main() (`app/main.c`)

1. `hal_clock_init()`: the PLL at 400 MHz, or HSI 64 MHz with `CLOCK=hsi` (`bsp/h7/hal_clock.c`).
2. `log_output_init()`: initializes and starts the log output driver chosen with `LOG_OUT=` (`services/log_output.c`): the console UART `hal_usart_console` (a pointer to `hal_usart3`: USART3 at 115200 baud, `bsp/h7/drv/hal_usart.c`), `hal_semihosting` or `hal_swo`. Log lines and `printf` before this are dropped.
3. `enable_processor_faults()`: separate handlers for MemManage, BusFault and UsageFault (`bsp/h7/hal_processor_faults.c`).
4. `led_init()` and `led_lamp_test()`: `led_init` initializes and starts the GPIO driver `hal_gpio` (`bsp/h7/drv/hal_gpio.c`), then all LEDs go on for 300 ms (`services/led.c`). If step 2 failed, the red LED stays on. Both drivers follow the lifecycle in [Drivers](../docs/design/drivers.md).
5. Boot banner: two `LOG_INF` lines, the second naming the log output and its bit rate (`log output: uart at 115200 baud`; none for semihosting).
6. `demo_start()`: only does something in `DEMO=` builds (`app/demo.c`).
7. Create the three tasks, the queue, the semaphore and the status mutex. Nothing runs yet.
8. `run_scheduler()`: tasks start, and this call never returns on the board.

## 3. What the tasks do

See the comment at the top of `main.c`. In short, every 5 seconds:

```text
timer task ──"Welcome to queue"──> data queue ──> rx task ──DATA_RECEIVED──> notify task
                                                                                │ give x2
                                                                                v
                                                     blink task <── blink semaphore
```

With `LOG_OUT=uart` a fourth task, `console`, reads what is typed on the PC (`./build.sh uart`, or stdin of the PC build) and runs each line as a shell command (`app/shell.c`: `help`, `tasks`, `led`, `fault`, `errors`, `status`, `reset`; the answers are log lines tagged `shell`). Between reads it sleeps on a task notification that the UART receive interrupt sends (`on_receive` in the driver config, `notify_task_setbit_from_isr`), so it uses no CPU while nothing is typed.

The timer callback also logs the status lines (`app/status.c`; the numbers are an illustration):

```text
I status : messages sent=2 received=1
I stack  : blink 912/2048 (44%), notify 840/2048 (41%), rx 1004/2048 (49%), timer 1144/2048 (55%)
```

The stack line reads like this. `blink 912/2048 (44%)` means the blink task has needed at most 912 bytes of the 2048 bytes it was given, since it started. It works because every stack is filled with a known pattern at creation, and the report counts how much of the pattern has been overwritten. A task near 100% is about to overflow into the memory below its stack, and above 75% a warning line names it. The pthread build has no such pattern, so it prints `not measured`.

## 4. How a log line gets out

`LOG_INF("rx", "got %s", data)` in a task:

1. `include/log.h`: the macro becomes `log_write(LOG_LEVEL_INF, "rx", "got %s", data)`.
2. `services/log.c` `log_write`: drops the line if its level is above `LOG=`, formats the timestamp, level letter, tag and message into one buffer on the stack, appends `\r\n`, and makes a single `log_output_write(line, length)`. (`printf` gets there too, through newlib's `_write` in `bsp/h7/startup/syscalls.c`.)
3. `services/log_output.c` `log_output_write`: `driver_write` on the `LOG_OUT` driver, which checks the driver is running and calls its write operation:
   - `uart`: `usart_write_op` in `bsp/h7/drv/hal_usart.c` (step 4).
   - `semi`: a semihosting `SYS_WRITE` (`bsp/h7/drv/hal_semihosting.c`); the core halts while OpenOCD prints the line.
   - `swo`: each byte into ITM stimulus port 0 (`bsp/h7/drv/hal_swo.c`), out on the SWO pin; OpenOCD captures it and `scripts/swo.py` unpacks it.
   - PC: all three write to stdout (`bsp/pc/`).
4. `bsp/h7/drv/hal_usart.c`: the whole line is copied into a 1 KB ring buffer with interrupts briefly off, so lines from different tasks never mix. `USART3_IRQHandler` then sends one byte per "transmit register empty" interrupt. In fault handlers or with interrupts off, it falls back to sending the bytes by polling.

## 5. How a queue send works (custom RTOS)

`send_to_queue(q, &c, 0)` in the timer task:

1. `os/kernel/queue.c` `send_to_queue`: starts a timeout, then `port_enter_critical()` (PRIMASK set: no interrupt, no task switch).
2. If the queue is full, `kernel_wait(q, &timeout)` gives up when the time is used up (0 ms here, so at once). Otherwise it calls `port_wait(q, ticks_left)`.
3. `os/rtos/task_scheduler.c` `port_wait`:
   - marks this task BLOCKED and records that it waits on `q` and for how long
   - pends PendSV
   - calls `enable_interrupt()`: PRIMASK clears, PendSV runs immediately and switches to another task
   - when this task runs again, it re-enters the critical section and returns
4. Back in `send_to_queue`: copy the item into the ring buffer, then `port_wake(q)`, which marks every task waiting on `q` READY. If one has a higher priority than the running task, PendSV is pended so it runs at once.
5. `port_exit_critical()`.

The pthread backend runs the same `queue.c`. Its `port_wait` is `pthread_cond_timedwait` and its `port_wake` is `pthread_cond_broadcast`. FreeRTOS doesn't use `queue.c` at all: `os/free/freertos.c` calls `xQueueSend`.

## 6. How a task switch happens (custom RTOS)

1. SysTick interrupts every 1 ms (`SysTick_Handler` in `os/rtos/task_scheduler.c`). It counts the tick, readies tasks whose wait timed out, and pends PendSV.
2. PendSV runs once no other interrupt is active (it has the lowest priority).
3. `PendSV_Handler` (assembly in C):
   - the hardware has already pushed R0-R3, R12, LR, PC and xPSR onto the running task's stack
   - the handler pushes R4-R11 (and S16-S31 if the task used the FPU)
   - it saves the stack pointer in the task's TCB
   - it asks `update_next_task()` which task is next (highest priority ready, round robin among equals)
   - it loads that task's stack pointer and pops its registers
4. The exception return pops the rest. The other task continues exactly where it was interrupted.

More detail: `docs/design/custom_rtos.md`.

## 7. When something goes wrong

| Symptom | Where it comes from |
|---|---|
| Red LED on, an `E` line | Any `LOG_ERR` (`services/log.c`) |
| Red LED on, no output at all | `log_output_init()` failed: the log output driver didn't start (`app/main.c`). With `LOG_OUT=semi`: no debugger attached. With `LOG_OUT=swo`: the clock isn't a multiple of the SWO rate. |
| Red LED blinking 1-4 times, `fault` lines | A CPU fault, `bsp/h7/hal_processor_faults.c`. Decode with `./build.sh decode h7-rtos`. |
| `stack overflow in task X` | Custom RTOS canary check, `update_next_task()` in `os/rtos/task_scheduler.c` |
| `W stack : X has used ...` | `app/status.c`: a task is close to its stack size |
| `kernel : ...` and a stop | `kernel_fatal()`: a kernel object was misused (NULL handle, blocking with interrupts off) |
| Yellow heartbeat stops | The scheduler or the blink task is stuck |

## Reference documents

Every source file starts with a header comment that says what the file is for and ends with a `Docs:` line. The project notes are named by path. The manuals are named by these short names, and their PDFs are in `docs/reference/` (index in [docs/README.md](../docs/README.md)):

| Short name | What it is | File |
|---|---|---|
| RM0433 | STM32H743 reference manual: every peripheral register (RCC, GPIO, USART, FLASH, PWR, EXTI) | `stm32h7/reference_manual_stm32h7.pdf` |
| Datasheet | STM32H743ZI pins, alternate functions, electrical limits | `stm32h7/datasheet_stm32h743zi.pdf` |
| PM0253 | Cortex-M7 programming manual: core registers, exceptions, SCB, SysTick, NVIC, FPU | `cortex-m7/programming_manual_cortex-m7_stm32h7_f7.pdf` |
| ARMv7-M ARM | Architecture reference: exception entry and return, EXC_RETURN, stack frames, fault status | `arm/reference_manual_armv7m_architecture.pdf` |
| AAPCS | Procedure call standard: which registers a function may clobber, 8-byte stack alignment | `arm/procedure_call_standard_arm.pdf` |
| UM1974 | Nucleo-144 user manual: LEDs, button, ST-LINK virtual COM port, solder bridges | `nucleo-144/user_manual_stm32_nucleo_144_boards.pdf` |
| MB1137 schematic | Nucleo-144 board schematic | `nucleo-144/MB1137 schematic.pdf` |

Also useful: `docs/reference/freertos/FreeRTOS.txt`, `docs/reference/gdb/` (GDB and OpenOCD commands), `docs/reference/scons/` (SCons manuals), `docs/reference/compiler/arm_compiler_tool_chain.txt`.

## Terms used in the comments

| Term | Meaning |
|---|---|
| TCB | Task control block: the scheduler's record of one task (saved stack pointer, state, priority) |
| MSP / PSP | The two stack pointers of the Cortex-M. Handlers use MSP; tasks of the custom RTOS use PSP. |
| PRIMASK | Core register: when set, no interrupt (and so no task switch) can happen; a critical section |
| PendSV | A software-triggered exception used to switch tasks once nothing more urgent is running |
| SysTick | The core's 24-bit timer, giving the 1 ms tick |
| EXC_RETURN | Special value in LR inside a handler: tells the CPU how to return (which stack, FPU frame or not) |
| Tick | One period of the RTOS clock: 1 ms on every backend here |
| High-water mark | The most stack a task has ever needed |
| Port | The few backend functions the shared kernel code needs (`os/kernel/include/kernel.h`) |
| HAL | Hardware abstraction layer: `bsp/include/hal_*.h` (services) and `bsp/include/drv/hal_*.h` (drivers), one implementation per board |
