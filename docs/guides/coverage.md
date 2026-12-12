# Coverage (gcov / gcovr)

Structural coverage: which lines the tests actually run. PC host first; **on-target** counters are dumped via OpenOCD semihosting to `/tmp/firmware_gcda/…`, then moved next to the `.gcno` files (GDB only invokes the dump; not a bare UART `BKPT`).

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

OpenOCD with `arm semihosting enable` plus **GDB `semihosting_fileio`** serves `SYS_OPEN` / `WRITE` on the host during dump. OpenOCD-native File-I/O can create files when the pathname lives in flash (the staging probe), but libgcov builds paths in RAM — those need GDB fileio. Do not leave `arm semihosting_fileio` on without GDB (the core waits forever). The dump command attaches GDB, enables fileio, `call firmware_gcov_dump()`, disables fileio, then resumes:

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
- `./build.sh coverage dump` / GUI **Dump board** clears board `.gcda`, prepares short paths under `/tmp/firmware_gcda/{libs,h7-rtos}/…`, attaches GDB with fileio, and **`call firmware_gcov_dump()`**. The image sets `GCOV_PREFIX` + `GCOV_PREFIX_STRIP` so writes stay under `/tmp` (not `$HOME`). Host then moves `.gcda` next to the `.gcno` files. Expect several minutes over ST-Link; the host line ends with `finished (N .gcda) in XmYs`. GUI **PC time** stamps job lines with the wall clock. UART: `semihost probe ok` → `fopen w+b probe ok` → `gcov dump done`.
- Probe codes: `-1` `/tmp` wb, `-2` `/tmp` w+b, `-3` staging root, `-4` nested staging (run `scripts/gcov_staging.sh prepare`).
- **Board report** before a successful dump fails with `no board .gcda`.

## What is measured
| Exercise | Sources |
|---|---|
| `./build.sh coverage pc` | Host unit tests + instrumented `pc` smoke |
| `./build.sh coverage dump` + `coverage board` | Instrumented H7 objects under `build/scons/libs/{app,services,bsp,os}/` |

Excluded from reports: `src/os/free/`, `test/`, `tools/`. Implementation: `scripts/coverage_report.sh`, `src/bsp/h7/gdb/coverage_dump.gdb`.

## CI
GitHub Actions runs the **PC** coverage suite and uploads `build/coverage/report/`. On-target coverage needs a board and is manual.

## Limits
- PC percentages are not Nucleo coverage.
- Do not leave `arm semihosting_fileio` enabled in OpenOCD after GDB detaches — file BKPTs will hang the firmware. The dump script turns it off before resume.
- Branch coverage (`gcovr --branches`) can be added later.
