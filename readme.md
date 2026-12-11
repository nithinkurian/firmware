# Quick start
```sh
./build.sh                    # build all targets (toolchain and scons are in tools/)
./build.sh run pc             # run the PC build, no board needed
./build.sh openocd            # terminal 1, board connected
./build.sh loadsemi h7-rtos   # terminal 2, flash; printf output shows in the openocd terminal
./build.sh debug h7-free      # flash and debug in gdb -tui
./build.sh uart               # serial console on the ST-LINK port, logged to build/logs/
./build.sh semi h7-rtos       # semihosting in one terminal: openocd + flash + console like uart
./build.sh DEMO=fault_div0    # build with an experiment, see Demos below
./build.sh gui                # the same from a web page: http://127.0.0.1:8765
bash test/smoke_pc.sh         # run the PC build and check its output (also in CI)
./build.sh help
```

Every build ends with a summary: one `rebuilt` line per image with its size, or `Up to date` when no
source changed. SCons compares file contents, so an unsaved editor buffer isn't seen.

`./build.sh gui` (`scripts/gui/`, Python standard library only) has buttons for build (with the
options below), clean, OpenOCD, load, load semi, UART, semihosting, run on PC and the logic analyzer.
Each button runs the `./build.sh` command shown above its output, in its own tab with the log colours,
an E/W/I/D level filter, a text filter, Stop (Ctrl-C), Clear (empties the tab, the command keeps
running) and Save; "Clear finished" closes every tab whose command has ended. A fault is decoded
from the selected tab (e.g. a live UART session), from a saved log in `build/logs/`, or from pasted
lines. Commands keep running when the page is reloaded. Debugging (`gdb -tui`) still needs a terminal.

Targets are named `<board>-<os>`, matching `src/bsp/<board>/` and `src/os/<os>/`; the list is in `SConstruct`:

| Target | Board (`src/bsp/`) | OS (`src/os/`) |
|---|---|---|
| `h7-rtos` | `h7`: STM32H743ZI Nucleo-144 | `rtos`: custom RTOS |
| `h7-free` | `h7`: STM32H743ZI Nucleo-144 | `free`: FreeRTOS |
| `pc` | `pc`: x86_64 host | `pthread`: pthreads (the only PC OS, so no suffix) |

Build options (not remembered, give them on every build):

| Option | Values | Default |
|---|---|---|
| `DEMO=` | experiments, see Demos | `none` |
| `LOG=` | `err`, `wrn`, `inf`, `dbg` | `dbg` |
| `COLOUR=` | `0` turns ANSI colours off | `1` |
| `OPT=` | `0`, `g`, `1`, `2`, `s` (`-O<level>` for every library) | `0` |
| `CLOCK=` | `pll400` (400 MHz from PLL1, not yet run on hardware), `hsi` (64 MHz, the reset clock) | `pll400` |

Outputs go to `build/scons/<target>/`: `firmware.elf` and `firmware_semi.elf`, plus `.map` and `.list` files and the generated `flash*.gdb` and `debug*.gdb` scripts. `build/scons/run.sh` repeats the load, debug and run actions and works from any directory, including a CI artifact.

Editor navigation (go to definition, errors as you type): every build also writes `compile_commands.json` in the top folder, with each file's flags from the board build (h7-rtos first, then h7-free, then pc). Install the clangd extension; `.vscode/settings.json` passes it `--query-driver` so it finds newlib's headers through `arm-none-eabi-gcc`. Then F12 or Ctrl+Click jumps to the definition.

# Code map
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
| Register-level GPIO and USART drivers | `src/bsp/h7/drivers/` |
| Logging, LEDs, serial port wrapper | `src/services/` |
| HAL used by app, services and OS (LED, serial, CPU) | `src/bsp/include/hal_*.h` |
| Build setup (targets, toolchain flags) | `SConstruct`, `target_*.py`, `site_scons/*.py`, `src/**/lib_*.py` |
| Tests (no board) | `test/`: script lint, UART tool, kernel timeouts, PC smoke test |
| GDB script templates | `src/bsp/h7/gdb/flash_template.gdb`, `src/bsp/h7/gdb/debug_template.gdb` |

Notes:
- [Reading the source](src/README.md): the code in the order it runs, from reset to a log line on the UART
- [Custom RTOS internals](docs/notes/custom_rtos.md)
- [Memory map and startup](docs/notes/memory_and_startup.md)
- [Flashing, debugging and semihosting](docs/notes/flash_debug_semihosting.md)
- [To do](docs/todo.md): planned work (WFI idle, watchdog, UART shell, tools download)

# Demos
`./build.sh DEMO=<name>` compiles one experiment from `src/app/demo.c`. `main()` calls `demo_start()` after the boot banner: fault demos fire there, the task demos create their own tasks next to the normal application. The setting is not remembered: the next build without `DEMO` goes back to the normal firmware. The fault handlers log CFSR/HFSR and the stacked registers (on the ST-LINK serial port at 115200 with `load`, or in the OpenOCD terminal with `loadsemi`), then blink the red LED: 1 = HardFault, 2 = MemManage, 3 = BusFault, 4 = UsageFault. Paste the dump into `./build.sh decode h7-rtos` to get the function, file:line and source line for PC, LR and the call chain (see [memory and startup](docs/notes/memory_and_startup.md#faults)).

| DEMO | What it does |
|---|---|
| `none` (default) | Normal firmware |
| `fault_undef` | Executes `0xFFFFFFFF` written to DTCM at `0x20010000`, UsageFault (undefined instruction) |
| `fault_invstate` | Jumps to an even address (Thumb bit clear), UsageFault (invalid state) |
| `fault_div0` | Integer divide by zero with the DIV_0_TRP trap enabled, UsageFault |
| `fault_div0_task` | Same, inside a demo task, so the fault frame is on PSP |
| `fpu_tasks` | Two demo tasks hold values in S16 across context switches, log every 1000 checks, error on a mismatch |
| `mco2` | Outputs SYSCLK/8 on MCO2 (PC9, CN8 pin 4) for a scope or logic analyzer: 8 MHz, or 50 MHz with `CLOCK=pll400` |

On the PC target the board demos log "not supported" and are skipped; `fpu_tasks` runs with a plain float.

# Logs and LEDs
Every line comes from `LOG_ERR/WRN/INF/DBG` in `src/services/include/log.h` and has the same layout: time since start (HH:MM:SS.mmm), level letter, tag, message. The first two lines are a boot banner: board, RTOS, build ID (for `decode`), git revision (`-dirty` if built with uncommitted changes), build time, why the chip reset (power-on, NRST pin, software/debugger, watchdog, brown-out; from `RCC_RSR`), and the system clock. Every 5 s two status lines follow: the message counters, and the stack use of each task.
```text
00:00:00.000 I boot   : h7 CustomRTOS build=09174b55 git=fb61fd8 (Dec 11 2026 00:15:02)
00:00:00.000 I boot   : reset cause: NRST pin (reset button or ST-LINK), clock: PLL1 400 MHz (HSI)
00:00:00.001 I boot   : starting the scheduler, a message every 5000 ms
00:00:05.009 I status : messages sent=1 received=0
00:00:05.009 I stack  : blink 912/2048 (44%), notify 840/2048 (41%), rx 1004/2048 (49%), timer 1144/2048 (55%)
00:00:05.014 I rx     : got "Welcome to queue" (16 bytes)
```
`rx 1004/2048 (49%)` means the rx task has needed at most 1004 bytes of its 2048-byte stack so far. Every stack is filled with a known pattern when the task is created, and the report counts how much of the pattern has been overwritten. A task above 75% gets a warning line naming it, and its stack should be made bigger. The PC build prints `stack : not measured on pthread` (host threads have no painted stack). The numbers above are an illustration; read the real ones from the board.
That is the info level: what happened, a few lines every 5 s. Debug adds the detail behind it: tasks starting, the timer sending, every notification and blink, EXTI interrupts, and LED changes on the PC. Debug lines are shown by default; `./build.sh LOG=inf` hides them.

Colours: the time is dark gray. The level letter is bold red `E`, bold yellow `W`, bold green `I` or gray `D`. Each tag keeps its own colour, so one task's lines are easy to follow. Error messages are bold red, warnings yellow, info in the normal colour, and debug messages gray so they stay in the background. The boot lines are white on yellow, so a restart stands out when scrolling back. `COLOUR=0` turns colours off.

## UART tool
`./build.sh uart` (`scripts/uart.py`, plain Python, no pyserial) finds the ST-LINK port, shows the output with colours and writes a clean copy with PC timestamps to `build/logs/`. Close gtkterm first: two programs on one port each get part of the bytes.
```sh
./build.sh uart                                              # monitor, Ctrl-C to stop
./build.sh uart --expect 'boot .*build=' --expect 'rx +: got' # PASS once both appear in order, else exit 1 after 30 s
./build.sh uart --decode h7-rtos                             # decode fault dumps as they arrive
./build.sh uart --decode h7-rtos --allow-errors --expect 'UsageFault'   # check a DEMO=fault_* build
```
`./build.sh semi <target>` is the same console for the semihosting image, which has no UART output. Semihosting output appears wherever OpenOCD prints, so `semi` starts OpenOCD itself and sends its output into the tool with `--port -`. Once OpenOCD listens, it flashes `firmware_semi.elf`. The options are the same as for `uart`, and logs go to `build/logs/semi_*.log`. OpenOCD's own `Info :` lines appear too. Stop any other OpenOCD first, because the ST-LINK can only be used by one. Ctrl-C stops both.
```sh
./build.sh semi h7-rtos
./build.sh semi h7-rtos --decode h7-rtos --expect 'rx +: got'
```
With `--expect`, any `E` line fails the run (exit 2) unless `--allow-errors` is given. `--fail REGEX` adds more failure patterns. `--port -` reads stdin. `test/test_uart_tool.py` tests the tool on a pseudo-terminal and runs in CI.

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
- semaphores (counting and binary)
- mutex (no priority inheritance in the custom RTOS)
- delay
- delay until
- task priorities (custom RTOS and FreeRTOS)
- stack high-water marks and overflow canary

## 2.2 Supported RTOSes
- Custom RTOS
- FreeRTOS
- pthread (PC)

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
- rtos simulator
- target dll
- Event driven pc testing
- Emacs + GDB
- trace support
- SWV over commandline
- debugging using IDE
- named pipe for hal simulation.


# 4. Firmware Features
- Abstraction with HAL
- clock/clock init
- semi hosting
- fault handling/ handlers

## *4.2 Planned*
- bootloader over UART,USB, SPI, I2C
- Serial Protocol for communication to PC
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
GitHub Actions (`.github/workflows/ci.yml`):
- Lint: shellcheck, UART tool tests, kernel timeout tests.
- Build: all targets, then the PC smoke test.
- Option builds: `OPT=2`, `CLOCK=hsi`, `DEMO=fpu_tasks`.

# Links
[Mark Down Cheatsheet](https://www.markdownguide.org/cheat-sheet/)

[Mark Down Sublime Package](https://packagecontrol.io/packages/MarkdownLivePreview)

[RTOS support](https://en.wikipedia.org/wiki/Comparison_of_real-time_operating_systems)