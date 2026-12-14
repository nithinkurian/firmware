# Coding standard

Short project rules (DO-178C-style practice, **no requirement IDs** yet). Applies to first-party code under `src/app`, `src/services`, `src/bsp` (except vendor-shaped startup), and `src/os` backends we maintain (`rtos`, `pthread`, `kernel`, FreeRTOS wrappers). Upstream FreeRTOS under `src/os/free/` follows its own tree.

## Language and style
- C11 (or the dialect the toolchain already uses); no C++ in firmware.
- Prefer clarity over cleverness. Match naming and layout of the file you edit.
- Public APIs get a short comment at the declaration (what, when to call, failure mode).
- Check return values that carry errors (`NULL`, `false`, negative codes).
- No dynamic allocation in application or service code — see below.

## No heap allocation after init
- **Allowed:** `create_task`, `create_queue`, `create_*_semaphore`, `create_mutex`, `create_and_start_software_timer` (and the kernel/FreeRTOS heap they use) **only before** `run_scheduler()`.
- **Forbidden after** `run_scheduler()` starts: those create APIs, and any direct `malloc` / `calloc` / `realloc` / `pvPortMalloc` in first-party code.
- `run_scheduler()` calls `rtos_end_init_phase()`; later create attempts log and fail (`NULL` / no-op path).
- Stacks, static/`bss` objects, and fixed pools (e.g. software timers) are fine at run time.
- CI: `test/static_analysis.sh` greps for heap calls outside the allowed create sites; the init-phase gate is covered by the build.

## Static analysis
- **cppcheck** on first-party trees (warnings treated as errors in CI).
- **MISRA C:2012** subset via cppcheck’s misra addon on `src/app` (except `shell.c` — addon crash on rule 7.4 in Ubuntu’s cppcheck 2.7) and `src/services`. Suppressions in `test/cppcheck/misra_suppressions.txt`; tighten over time.
- The addon may create temporary `*.dump` files beside sources; they are disposable (gitignored / deleted by `test/static_analysis.sh`).
- Run locally: `./build.sh test static` (needs `cppcheck` installed).

## Logging and faults
- Use `LOG_*` with a short tag; do not spam in hot paths at `inf`/`dbg` unless diagnosing.
- Fault paths may stop the board; do not allocate or take locks there.

## Testing
- Prefer PC unit/smoke tests for logic; board checks for hardware.
- Do not commit secrets, local paths, or huge binaries outside `tools/` policy.
