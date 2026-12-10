# Quick start
```sh
./build.sh                                        # build all targets (toolchain and scons are in tools/)
./build.sh run x86_64-pthread                     # run the PC build, no board needed
./build.sh openocd                                # terminal 1, board connected
./build.sh loadsemi stm32h743_nucleo-custom_rtos  # terminal 2, flash; printf output shows in the openocd terminal
./build.sh debug stm32h743_nucleo-freertos        # flash and debug in gdb -tui
./build.sh DEMO=fault_div0                        # build with a startup experiment, see Demos below
./build.sh help
```

Targets are named `<board>-<os>`, matching `src/bsp/<board>/` and `src/os/<os>/`; the list is in `SConstruct`:

| Target | Board | RTOS |
|---|---|---|
| `stm32h743_nucleo-custom_rtos` | STM32H743ZI Nucleo | Custom RTOS |
| `stm32h743_nucleo-freertos` | STM32H743ZI Nucleo | FreeRTOS |
| `x86_64-pthread` | PC | pthreads |

Outputs go to `build/scons/<target>/`: `firmware.elf` and `firmware_semi.elf`, plus `.map` and `.list` files and the generated `flash*.gdb` and `debug*.gdb` scripts. `build/scons/run.sh` repeats the load, debug and run actions and works from any directory, including a CI artifact.

# Code map
| Topic | Where |
|---|---|
| Application (tasks, queue, timer, semaphore demo) | `src/common/main.c` |
| RTOS API shared by all backends | `src/os/include/rtos.h` |
| Custom RTOS scheduler, SysTick, PendSV context switch | `src/os/custom_rtos/task_scheduler.c`, `src/bsp/stm32h743_nucleo/hal_cpu.c` |
| Custom RTOS queue, notification, timer, semaphore | `src/os/custom_rtos/*.c` |
| FreeRTOS kernel and wrapper | `src/os/freertos/`, wrapper in `freertos.c` |
| pthread backend for the PC build | `src/os/pthread/` |
| Vector table, Reset_Handler, SystemInit | `src/bsp/stm32h743_nucleo/stm32_startup.c` |
| Linker script and memory map | `src/bsp/stm32h743_nucleo/stm32_ls.ld` |
| newlib syscalls (`_write`, `_sbrk`) | `src/bsp/stm32h743_nucleo/syscalls.c` |
| Fault enable and handlers | `src/bsp/stm32h743_nucleo/hal_processor_faults.c` |
| Fault and clock experiments | `hal_processor_faults_test.c`, `hal_clock_measurement_test.c` |
| Register-level GPIO and USART drivers | `src/bsp/stm32h743_nucleo/stm32h743xx_*_driver.c` |
| HAL used by common code (LED, serial, CPU) | `src/bsp/include/hal_*.h` |
| Build setup (targets, toolchain flags) | `SConstruct`, `target_*.py`, `site_scons/Environments.py`, `src/**/lib_*.py` |
| GDB script templates | `src/flash_template.gdb`, `src/debug_template.gdb` |

Notes:
- [Custom RTOS internals](docs/notes/custom_rtos.md)
- [Memory map and startup](docs/notes/memory_and_startup.md)
- [Flashing, debugging and semihosting](docs/notes/flash_debug_semihosting.md)

# Demos
`./build.sh DEMO=<name>` compiles one experiment into `main()`, after the UART is initialised, or into the tasks. The setting is not remembered: the next build without `DEMO` goes back to the normal firmware. The fault handlers report through `printf`: on the ST-LINK serial port (115200) with `load`, or in the OpenOCD terminal with `loadsemi`.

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