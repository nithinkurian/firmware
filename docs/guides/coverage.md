# Coverage (gcov / gcovr)

Structural coverage of the **PC** code path: which lines the host tests actually run. This is the first DO-178C-style measurement step (no requirement IDs yet). Board/target coverage via semihosting is later.

## Run
```sh
pip install --user gcovr          # once
./build.sh test coverage          # unit tests + COVERAGE=1 pc smoke + report
```

Report: `build/coverage/report/summary.txt` and `build/coverage/report/index.html`.

Or by hand:
```sh
./build.sh COVERAGE=1 pc
bash test/smoke_pc.sh
gcovr --root . --filter 'src/' --exclude 'src/os/free/' --exclude 'test/' --html-details build/coverage/report/index.html
```

`COVERAGE=1` only affects the x86 (pc) compiler flags (`--coverage` in `site_scons/Environments.py`). Board targets ignore it. Rebuild without `COVERAGE=1` before normal debugging so objects are not instrumented.

## What is measured
| Exercise | Sources |
|---|---|
| Host unit tests (`kernel`, `driver`, `shell` sources) | `notification.c`, `driver.c`, `shell.c`, timeout helpers |
| `smoke_pc.sh` on `COVERAGE=1 pc` | app, services, bsp/pc, os/pthread (+ shared kernel) |

Excluded: `src/os/free/` (upstream FreeRTOS), `test/`, `tools/`.

## CI
GitHub Actions runs `./build.sh test coverage` after the normal build job and uploads `build/coverage/report/`.

## Limits
- Numbers are for the **host** port, not the Nucleo image.
- A high percentage here does not mean the board path is tested; use it to find dead code and untested branches on the shared and pc layers.
- Branch coverage (`gcovr --branches`) can be added when the line baseline is useful.
