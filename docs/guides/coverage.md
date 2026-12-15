# Coverage (gcov / gcovr)

Structural coverage: which lines the tests actually run. PC host first; **on-target** counters are packed in RAM on the MCU, pulled once with GDB `dump binary memory` into `/tmp/firmware_gcda/bundle.bin`, unpacked to `.gcda`, then moved next to the `.gcno` files.

Reports and viewing are also in the [Web GUI](gui.md) **Coverage** section.

## PC (host)
```sh
pip install --user gcovr          # once
./build.sh coverage pc            # or: ./build.sh test coverage
```

Report: `build/coverage/report/summary.txt` and `build/coverage/report/index.html`.

`COVERAGE=1` adds `--coverage` on the x86 toolchain. Rebuild without it for normal PC debugging. A `COVERAGE=1` image prints `coverage: on` in the boot banner.

## Board (on-target, h7-rtos)
Instrument `app`, `services`, `bsp/h7` and the custom RTOS (not FreeRTOS — too large).

OpenOCD-native `SYS_OPEN` cannot use the RAM pathnames libgcov builds (flash-only on HLA). GDB fileio works but is minutes over ST-Link. Instead the image buffers `.gcda` in RAM; GDB pulls one bundle. The dump command attaches GDB, `call firmware_gcov_dump()`, `dump binary memory`, then resumes:

```sh
./build.sh COVERAGE=1 LOG_OUT=uart h7-rtos   # GUI: set COVERAGE=1 then Build
./build.sh openocd                          # keep running
./build.sh load h7-rtos                     # leaves OpenOCD up when COVERAGE=1
# exercise the firmware (UART / GUI) …
./build.sh coverage dump h7-rtos            # or GUI: Dump board
./build.sh coverage board                   # or GUI: Board report → View board
```

Prefer **h7-rtos**. `h7-free` does not instrument FreeRTOS sources. Files with Thumb IT-block assembly are also left uninstrumented (`hal_cpu.c`, `hal_processor_faults.c`, `task_scheduler.c`) because `-fprofile-arcs` breaks their assembler output.

### Requirements
- OpenOCD running; image built and loaded with `COVERAGE=1`.
- `./build.sh coverage dump` / GUI **Dump board** clears board `.gcda`, prepares dirs under `/tmp/firmware_gcda/…`, attaches GDB, **`call firmware_gcov_dump()`** (in-RAM bundle), then **`dump binary memory`**. Host unpacks `bundle.bin` and moves `.gcda` next to the `.gcno` files. Typically a few seconds; host line ends with `finished (N .gcda) in Xs`. GUI **PC time** stamps job lines with the wall clock. UART: `gcov dump start` → `gcov dump done (N files, B bytes)`.
- **Board report** before a successful dump fails with `no board .gcda`.

## What is measured
| Exercise | Sources |
|---|---|
| `./build.sh coverage pc` | Host unit tests + instrumented `pc` smoke (searches only `pc` / pthread trees — not H7 `.gcda`) |
| `./build.sh coverage dump` + `coverage board` | Instrumented H7 objects under `build/scons/libs/…/h7` + `os/rtos` (+ target `syscalls`); uses `arm-none-eabi-gcov` |

Excluded from reports: `src/os/free/`, `test/`, `tools/`. Implementation: `scripts/coverage_report.sh`, `src/bsp/h7/gdb/coverage_dump.gdb`.

## CI
GitHub Actions runs the **PC** coverage suite and uploads `build/coverage/report/`. On-target coverage needs a board and is manual.

## Limits
- PC percentages are not Nucleo coverage.
- Board dump uses an in-RAM bundle + GDB memory dump (not `semihosting_fileio`; that was too slow over ST-Link).
- Branch coverage (`gcovr --branches`) can be added later.
