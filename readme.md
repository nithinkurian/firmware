# Quick start
```sh
./build.sh                    # build all targets (toolchain and scons are in tools/)
./build.sh run pc             # run the PC build, no board needed
./build.sh openocd            # terminal 1, board connected
./build.sh loadsemi h7-rtos   # terminal 2, flash; printf output shows in the openocd terminal
./build.sh debug h7-free      # flash and debug in gdb -tui
./build.sh DEMO=fault_div0    # build with a startup experiment, see Demos below
./build.sh help
```

Targets are named `<board>-<os>`, matching `src/bsp/<board>/` and `src/os/<os>/`; the list is in `SConstruct`:

| Target | Board (`src/bsp/`) | OS (`src/os/`) |
|---|---|---|
| `h7-rtos` | `h7`: STM32H743ZI Nucleo-144 | `rtos`: custom RTOS |
| `h7-free` | `h7`: STM32H743ZI Nucleo-144 | `free`: FreeRTOS |
| `pc` | `pc`: x86_64 host | `pthread`: pthreads (the only PC OS, so no suffix) |

Outputs go to `build/scons/<target>/`: `firmware.elf` and `firmware_semi.elf`, plus `.map` and `.list` files and the generated `flash*.gdb` and `debug*.gdb` scripts. `build/scons/run.sh` repeats the load, debug and run actions and works from any directory, including a CI artifact.

# Code map
| Topic | Where |
|---|---|
| Application (tasks, queue, timer, semaphore demo) | `src/common/main.c` |
| RTOS API shared by all backends | `src/os/include/rtos.h` |
| Custom RTOS scheduler, SysTick, PendSV context switch | `src/os/rtos/task_scheduler.c`, `src/bsp/h7/hal_cpu.c` |
| Custom RTOS queue, notification, timer, semaphore | `src/os/rtos/*.c` |
| FreeRTOS kernel and wrapper | `src/os/free/`, wrapper in `freertos.c` |
| pthread backend for the PC build | `src/os/pthread/` |
| Vector table, Reset_Handler, SystemInit | `src/bsp/h7/stm32_startup.c` |
| Linker script and memory map | `src/bsp/h7/stm32_ls.ld` |
| newlib syscalls (`_write`, `_sbrk`) | `src/bsp/h7/syscalls.c` |
| Fault enable and handlers | `src/bsp/h7/hal_processor_faults.c` |
| Fault and clock experiments | `hal_processor_faults_test.c`, `hal_clock_measurement_test.c` |
| Register-level GPIO and USART drivers | `src/bsp/h7/stm32h743xx_*_driver.c` |
| HAL used by common code (LED, serial, CPU) | `src/bsp/include/hal_*.h` |
| Build setup (targets, toolchain flags) | `SConstruct`, `target_*.py`, `site_scons/Environments.py`, `src/**/lib_*.py` |
| GDB script templates | `src/flash_template.gdb`, `src/debug_template.gdb` |

Notes:
- [Custom RTOS internals](docs/notes/custom_rtos.md)
- [Memory map and startup](docs/notes/memory_and_startup.md)
- [Flashing, debugging and semihosting](docs/notes/flash_debug_semihosting.md)

# Demos
`./build.sh DEMO=<name>` compiles one experiment into `main()`, after the UART is initialised, or into the tasks. The setting is not remembered: the next build without `DEMO` goes back to the normal firmware. The fault handlers log CFSR/HFSR and the stacked registers (on the ST-LINK serial port at 115200 with `load`, or in the OpenOCD terminal with `loadsemi`), then blink the red LED: 1 = HardFault, 2 = MemManage, 3 = BusFault, 4 = UsageFault. Paste the dump into `./build.sh decode h7-rtos` to get the function, file:line and source line for PC, LR and the call chain (see [memory and startup](docs/notes/memory_and_startup.md#faults)).

| DEMO | What it does |
|---|---|
| `none` (default) | Normal firmware |
| `fault_undef` | Executes `0xFFFFFFFF` written to DTCM at `0x20010000`, UsageFault (undefined instruction) |
| `fault_invstate` | Jumps to an even address (Thumb bit clear), UsageFault (invalid state) |
| `fault_div0` | Integer divide by zero with the DIV_0_TRP trap enabled, UsageFault |
| `fault_div0_task` | Same, inside an RTOS task, so the fault frame is on PSP |
| `fpu_tasks` | Two tasks hold values in S16 across context switches, prints `FPU ... ok` or `MISMATCH` |
| `mco2` | Outputs SYSCLK/8 on MCO2 (PC9, CN8 pin 4) for a scope or logic analyzer |

On the PC target these functions are empty stubs.

# Logs and LEDs
Every line comes from `LOG_ERR/WRN/INF/DBG` in `src/include/log.h` and has the same layout: time since start (HH:MM:SS.mmm), level letter, tag, message.
```text
00:00:10.008 I timer  : sending "Welcome to queue" (16 bytes)
00:00:10.014 I rx     : got "Welcome to queue" (16 bytes)
```
Errors are bold red, warnings yellow, debug gray. `./build.sh LOG=dbg` shows debug lines and `COLOUR=0` turns colours off.

| LED | Meaning |
|---|---|
| All three | On briefly at reset (lamp test) |
| Yellow | Heartbeat: short flash every second, two long blinks after each received message |
| Blue | Short pulse for every message received from the queue |
| Red | Errors only: turned on by any `LOG_ERR` and stays on; blinks the fault code in fault handlers |

# 1.Board
- STM32H743ZI Nucleo
- PC

# 2.RTOS

## 2.1 Supported Features
- notification
- Queue
- Software timer
- semaphores
- delay
- delay until

### *2.1.1 Planned*
- task priority

## 2.2 Supported RTOSes
- Custom RTOS
- FreeRTOS
- x86 pthread

### *2.2.1 Planned*
- μC/OS-III
- ThreadX
- Zephyr
- Mynewt


# 3. Build Environment

## 3.1 Build System
- scons

## 3.2 Loading
- automated loading using gdb

## 3.3 Debugging
- Loading and debugging using gdb

## *3.4 Planned*
- PC test
- rtos simulator
- target dll
- Event driven pc testing
- Emacs + GDB
- trace support
- SWV over commandline
- debugging using IDE
- named pipe for hal simulation.
- Testing source to seperate place


# 4. Firmware Features
- Abstraction with HAL
- clock/clock init
- semi hosting
- fault handling/ handlers

## *4.2 Planned*
- bootloader over UART,USB, SPI, I2C
- Serial Protocol for communication to PC
- Need to improve x86 tick interval to ms
- C++


# 5. Peripherals
## 5.1 Planned
- GPIO
- UART
- Timer
- I2C
- SPI
- USB
- DMA
- FLASH
- RTC
- Ethernet
- CRC
- Hardware Semaphore
- TCM
- Watch dog
- Cache

# 6. Tools
## *6.1 Planned*
- PC Tool for symbol viewing : Symbol Viewer Tool
- PC Tool Parameter Viewer Tool
- Wireshark pluggin to sniff
- GUI application to connect over named pipe to visualize
- BinaryFlasher PC tool for flashing over boot loader

# 7. CI-CD
TBD

# Links
[Mark Down Cheatsheet](https://www.markdownguide.org/cheat-sheet/)

[Mark Down Sublime Package](https://packagecontrol.io/packages/MarkdownLivePreview)

[RTOS support](https://en.wikipedia.org/wiki/Comparison_of_real-time_operating_systems)