# Roadmap

What the project does today, what is next, and ideas for later.

## Done
- Boards: STM32H743ZI Nucleo-144, PC (x86_64 host).
- RTOS backends: custom RTOS, FreeRTOS, pthread (PC), behind one API (`src/os/include/rtos.h`).
- RTOS features: task notification, queue, software timer, counting and binary semaphores, mutex (no priority inheritance in the custom RTOS), delay, delay until, task priorities (custom RTOS and FreeRTOS), stack high-water marks and an overflow canary.
- Firmware: HAL between application and board, clock setup (HSI or PLL1 400 MHz), fault handlers with a decodable dump.
- Drivers: one lifecycle for all (`src/services/driver.c`), used by the console UART, semihosting, SWO and the GPIO pins.
- Log output chosen at build time with `LOG_OUT=uart|semi|swo`, one image per target (semihosting and SWO not yet tested on the board).
- Build and tools: SCons, flashing and debugging through OpenOCD and GDB, UART, semihosting and SWO consoles with logs, fault decoder, web GUI, CI on GitHub Actions.

## Next
In this order:
1. **DO-178C-style practices** (no requirement IDs for now): a written coding standard, cppcheck with the MISRA addon in CI, no allocation after init, structural coverage with gcov and gcovr for the PC build in CI.
2. **Coverage on the target**: gcov data written out through semihosting, reported with gcovr.

## Idle task sleeps with WFI
The custom RTOS idle task is a busy `while(1);`. Using `__asm volatile("wfi")` in the loop stops the
core until the next interrupt (SysTick at the latest), which is the standard idle pattern and saves power.
- `src/os/rtos/task_scheduler.c`, `idle_task()`.
- FreeRTOS does the same through `configUSE_IDLE_HOOK` / `vApplicationIdleHook()` or tickless idle.
- Debugging note: on some parts WFI stops the debug clock; the H7 keeps the debugger connected
  if `DBGMCU->CR` has DBGSLEEP_D1 set (OpenOCD sets it on reset init).

## Watchdog (IWDG1)
Nothing catches a hang today. The boot banner already reports `reset cause: independent watchdog`.
- Start IWDG1 in `main()` with a timeout of ~2 s (LSI 32 kHz, prescaler and reload in IWDG1->PR/RLR,
  key sequence 0x5555 / 0xCCCC / 0xAAAA in IWDG1->KR).
- Feed it (0xAAAA) from the heartbeat in `led_blink_task`, so a stuck scheduler or task stops the feed.
- `DEMO=watchdog`: stop feeding after 10 s, expect a reset and the banner to show the watchdog cause.
- Freeze it while the debugger halts the core: DBGMCU->APB4FZ1 bit DBG_IWDG1, otherwise every
  breakpoint resets the board.

## UART receive and a command shell
Done: interrupt-driven RX into a ring buffer per instance (RX FIFO threshold and receiver timeout),
`driver_read`, an `on_receive` callback that wakes the `console` task with a task notification, and
a shell in `app/shell.c` (`help`, `tasks`, `led`, `fault`, `errors`, `status`, `reset`; see
[Logs](guides/logs.md#shell-commands)). `scripts/uart.py` and the GUI send typed lines. Ideas:
- More commands: `demo fpu` (start the FPU tasks at run time), `log <level>` (change the level
  without a rebuild), `mco2`, `heap` (FreeRTOS free heap).
- Line editing on the board side (backspace, history) would need echo from the firmware, which the
  tools don't expect today: they send whole lines.

## Git LFS or a download script for tools/
`tools/` holds the ARM toolchain, SCons, OpenOCD bits and the logic analyzer AppImage, which makes
the repository heavy to clone.
- Option 1: Git LFS for `tools/**` (needs rewriting history to shrink existing clones).
- Option 2: keep `tools/` out of git and add `scripts/fetch_tools.sh` that downloads pinned versions
  and checks their SHA-256; `build.sh` already falls back to tools on PATH.

## Ideas for later
- RTOSes: μC/OS-III, ThreadX, Zephyr, Mynewt ([comparison](https://en.wikipedia.org/wiki/Comparison_of_real-time_operating_systems)).
- Build and debug: RTOS simulator, target DLL, event-driven PC testing, Emacs + GDB, trace support, debugging from an IDE, named pipe for HAL simulation.
- Firmware: bootloader over UART, USB, SPI and I2C; a serial protocol to the PC; C++.
- Peripherals: GPIO and UART are started (drivers in `src/bsp/h7/drv/`), and the console UART transmits and receives by DMA (`docs/design/dma.md`). Planned: timer, I2C, SPI, USB, flash, RTC, Ethernet, CRC, hardware semaphore, TCM, watchdog, cache.
- PC tools: symbol viewer, parameter viewer, Wireshark plugin to sniff the link, a GUI over a named pipe to visualize, a binary flasher over the bootloader.
