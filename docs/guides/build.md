# Build

```sh
./build.sh                    # build all targets (toolchain and scons are in tools/)
./build.sh pc                 # one target only
./build.sh CLOCK=hsi LOG=inf  # with options
./build.sh clean
./build.sh help               # every command and option
```

## Targets
Targets are named `<board>-<os>`, matching `src/bsp/<board>/` and `src/os/<os>/`; the list is in `SConstruct`:

| Target | Board (`src/bsp/`) | OS (`src/os/`) |
|---|---|---|
| `h7-rtos` | `h7`: STM32H743ZI Nucleo-144 | `rtos`: custom RTOS |
| `h7-free` | `h7`: STM32H743ZI Nucleo-144 | `free`: FreeRTOS |
| `pc` | `pc`: x86_64 host | `pthread`: pthreads (the only PC OS, so no suffix) |

## Options
Options are not remembered: give them on every build. A build without them goes back to the defaults.

| Option | Values | Default |
|---|---|---|
| `DEMO=` | experiments, see [Demos](demos.md) | `none` |
| `LOG=` | `err`, `wrn`, `inf`, `dbg` | `dbg` |
| `COLOUR=` | `0` turns ANSI colours off | `1` |
| `OPT=` | `0`, `g`, `1`, `2`, `s` (`-O<level>` for every library) | `0` |
| `CLOCK=` | `pll400` (400 MHz from PLL1, not yet run on hardware), `hsi` (64 MHz, the reset clock) | `pll400` |
| `LOG_OUT=` | `uart` (USART3, ST-LINK serial port), `semi` (semihosting, through OpenOCD), `swo` (SWO pin, through OpenOCD); see [where output goes](debug.md#where-output-goes) | `uart` |
| `UART_DMA=` | `1`: the console UART transmits and receives by DMA; `0`: with its FIFO interrupts; see [DMA](../../src/bsp/h7/dma.md). The PC ignores it | `1` |
| `COVERAGE=` | `1`: gcov on PC and h7 (not FreeRTOS); board dump via host `./build.sh coverage dump` / GUI Dump board; see [Coverage](coverage.md) | `0` |

## Output
Everything goes to `build/scons/<target>/`: `firmware.elf`, `.map` and `.list` files, and for board targets the generated `flash.gdb` and `debug.gdb` scripts and `build_info.txt` (the `LOG_OUT` and `CLOCK` the image was built with, read by the `semi` and `swo` consoles). The libraries are in `build/scons/libs/<lib>/<variant>/`. `build/scons/run.sh` repeats the load, debug and run actions and works from any directory, including a CI artifact.

Every build ends with a summary: one `rebuilt` line per image with its size, or `Up to date` when no source changed.
```text
  rebuilt  h7-rtos/firmware.elf         text=27948 data=132 bss=1676
  rebuilt  pc/firmware.elf              text=22577 data=1012 bss=712
```
SCons compares file contents, not times. An unsaved editor buffer isn't seen, and a change that leaves the object code the same (a comment at the very end of a file) rebuilds nothing, which is correct.

## How the build is put together
- `SConstruct`: targets, options, the list of libraries, `compile_commands.json`.
- `site_scons/Environments.py`: compiler flags for the board (`get_stm32_env`) and the PC (`get_x86_64_env`).
- `src/**/lib_*.py`: one script per library. `app` and `services` have one script for every board (`lib_type` picks the compiler); `bsp` and `os` have one per board or backend.
- `target_h7.py`, `target_pc.py`: link the libraries into the images, generate the GDB scripts.

The libraries are `app`, `services`, `bsp` and `os`, linked as a group, so their order doesn't matter. See [Reading the source](../../src/walkthrough.md) for what is in each folder.

## Editor navigation
Every build also writes `compile_commands.json` in the top folder, with each file's flags from the board build (h7-rtos first, then h7-free, then pc). Install the clangd extension; `.vscode/settings.json` passes it `--query-driver` so it finds newlib's headers through `arm-none-eabi-gcc`. Then F12 or Ctrl+Click jumps to the definition.

## Tests and CI
No board needed:
```sh
PATH="$HOME/.local/bin:$PATH" bash test/lint_scripts.sh   # bash -n and shellcheck on the scripts
python3 test/test_uart_tool.py                            # UART tool on a pseudo-terminal
python3 test/test_swo_tool.py                             # ITM packet decoder (scripts/swo.py)
python3 test/test_consoles.py                             # semi and swo consoles with fake openocd and gdb
python3 test/test_gui_server.py                           # web GUI server: builds and runs pc through it
bash test/smoke_pc.sh                                     # runs the pc build, checks its log lines
gcc -Wall -Isrc/os/kernel/include -Isrc/os/include test/test_kernel_timeout.c -o /tmp/t && /tmp/t
gcc -Wall -Isrc/os/kernel/include -Isrc/os/include test/test_notification.c src/os/kernel/notification.c -o /tmp/t && /tmp/t
gcc -Wall -Isrc/os/rtos/include test/test_timeout_list.c -o /tmp/t && /tmp/t
gcc -Wall -Isrc/services/include test/test_driver.c src/services/driver.c -o /tmp/t && /tmp/t
```
`./build.sh coverage pc` (same as `./build.sh test coverage`) runs gcov on the unit tests and a `COVERAGE=1` PC smoke build, then gcovr; `./build.sh coverage board` builds a report from on-target `.gcda` ([Coverage](coverage.md)). Neither is part of `test all`. The GUI Coverage section runs these and serves the HTML.

GitHub Actions (`.github/workflows/ci.yml`) runs them all:
- Lint: shellcheck, **static analysis** (cppcheck + MISRA subset + heap policy — [Coding standard](coding_standard.md)), UART tool tests, SWO decoder and console tests, kernel timeout tests, driver lifecycle tests.
- Build: all targets, the PC smoke test, the GUI server tests, then **coverage** (gcovr report artifact).
- Option builds: `OPT=2`, `CLOCK=hsi`, `UART_DMA=0`, `DEMO=fpu_tasks`, `LOG_OUT=swo`, `LOG_OUT=semi`, and the PC smoke test again on the `LOG_OUT=semi` build.

## Bench LAN (Pi)
`./build.sh pi-static`, `pi-smoke`, `pi-smoke install` — IPs, SSH, watcher: [Bench LAN](bench_lan.md). Full command list: `./build.sh help`.
