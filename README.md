# firmware

Learning firmware for the STM32H743ZI Nucleo-144 board, written from the registers up: startup code, register-level drivers, a HAL, a custom RTOS next to FreeRTOS, and the same application built for the PC on pthreads so most of it runs without a board.

## Quick start
```sh
./build.sh                    # build all targets (toolchain and scons are in tools/)
./build.sh run pc             # run the PC build, no board needed
./build.sh openocd            # terminal 1, board connected
./build.sh debug h7-free      # terminal 2, flash and debug in gdb -tui
./build.sh uart               # serial console on the ST-LINK port, logged to build/logs/
./build.sh LOG_OUT=semi h7-rtos && ./build.sh semi h7-rtos   # logs over semihosting: openocd + flash + console
./build.sh LOG_OUT=swo h7-rtos && ./build.sh swo h7-rtos     # logs over the SWO pin, same idea
./build.sh DEMO=fault_div0    # build with an experiment
./build.sh gui                # the same from a web page: http://127.0.0.1:8765
bash test/smoke_pc.sh         # run the PC build and check its output (also in CI)
./build.sh help
```

| Target | Board | OS |
|---|---|---|
| `h7-rtos` | STM32H743ZI Nucleo-144 | custom RTOS |
| `h7-free` | STM32H743ZI Nucleo-144 | FreeRTOS |
| `pc` | x86_64 host | pthreads |

## Documentation
All documents are listed in [docs/README.md](docs/README.md). The main ones:
- [Building](docs/guides/building.md): targets, options, outputs, editor setup, tests and CI
- [Flashing and debugging](docs/guides/flashing_and_debugging.md): OpenOCD, GDB, semihosting, SWO, where output goes (`LOG_OUT`)
- [Logs, LEDs and the consoles](docs/guides/logs.md): log format, UART, semihosting and SWO consoles, decoding faults
- [Demos](docs/guides/demos.md): `DEMO=` experiments (faults, FPU context, clock output)
- [Web GUI](docs/guides/gui.md)
- [Drivers](docs/design/drivers.md): the lifecycle every driver follows
- [Reading the source](src/README.md): the code in the order it runs, from reset to a log line on the UART
- [Roadmap](docs/roadmap.md): what is done, what is next

## Code map
| Topic | Where |
|---|---|
| Application (tasks, queue, timer, semaphore, mutex) | `src/app/main.c` |
| `DEMO=` experiments | `src/app/demo.c`, board parts in `src/bsp/<board>/hal_demo.c` |
| RTOS API shared by all backends | `src/os/include/rtos.h` |
| Queue, semaphore, mutex, notification, delay, timers (custom RTOS and pthread) | `src/os/kernel/`, port in `kernel.h` |
| Custom RTOS scheduler, SysTick, PendSV context switch | `src/os/rtos/task_scheduler.c`, `src/bsp/h7/hal_cpu.c` |
| FreeRTOS kernel and wrapper | `src/os/free/`, wrapper in `freertos.c` |
| pthread port for the PC build | `src/os/pthread/task_scheduler.c` |
| System clock (HSI or PLL1 400 MHz) | `src/bsp/h7/hal_clock.c` |
| Vector table, Reset_Handler, SystemInit | `src/bsp/h7/startup/stm32_startup.c` |
| Linker script and memory map | `src/bsp/h7/startup/stm32_ls.ld` |
| newlib syscalls (`_write`, `_sbrk`) | `src/bsp/h7/startup/syscalls.c` |
| Fault enable and handlers | `src/bsp/h7/hal_processor_faults.c` |
| Driver lifecycle (init, start, read/write/ioctl, stop, deinit) | `src/services/driver.c`, `src/services/include/driver.h` |
| Drivers (driver.h lifecycle) | `src/bsp/include/drv/hal_*.h`, `src/bsp/h7/drv/` |
| Logging, LEDs, serial port wrapper | `src/services/` |
| HAL services used by app, services and OS (CPU, clock, board, faults, demos) | `src/bsp/include/hal_*.h` |
| Build setup (targets, toolchain flags) | `SConstruct`, `target_*.py`, `site_scons/*.py`, `src/**/lib_*.py` |
| Tests (no board) | `./build.sh test [suite]` (`test/run_tests.sh`), also the GUI's Tests section: script lint, UART and SWO tools, consoles, kernel timeouts, driver lifecycle, PC smoke test, GUI server |
| GDB script templates | `src/bsp/h7/gdb/flash_template.gdb`, `src/bsp/h7/gdb/debug_template.gdb` |
| Web GUI | `scripts/gui/` |
