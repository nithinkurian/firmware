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
[Console](guides/console.md#shell-commands)). `scripts/uart.py` and the GUI send typed lines. Ideas:
- More commands: `demo fpu` (start the FPU tasks at run time), `log <level>` (change the level
  without a rebuild), `mco2`, `heap` (FreeRTOS free heap).
- Line editing on the board side (backspace, history) would need echo from the firmware, which the
  tools don't expect today: they send whole lines.

## DMA memory-to-memory copy
The console UART already uses DMA (`src/bsp/h7/dma.md`). Next, a copy with no peripheral, to
learn the parts the UART doesn't need:
- `DIR` = 10 (memory to memory): `PAR` is the source, `M0AR` the destination, `PINC` and `MINC`;
  no DMAMUX request, `EN` starts it. Direct mode isn't allowed here, so the FIFO is used
  (`FCR.DMDIS`, threshold), with `PSIZE`/`MSIZE` and `PBURST`/`MBURST`.
- `src/bsp/h7/dma_copy.c` on DMA2 stream 0 (free), two 16 KB buffers in AXI SRAM, and
  `hal_demo_dma_copy()` (the PC version returns false, like the fault demos).
- Shell `copy [bytes]`: DWT cycles and MB/s for `memcpy`, DMA bytes, DMA words and DMA words with
  4-beat bursts, each copy checked; plus how far a CPU loop gets while the DMA copies.
- Shell tests, and a memory-to-memory section in `dma.md`. Exercises: a source in the DTCM
  (transfer error), a length that is not a multiple of 4, SRAM1 against AXI SRAM.

## Git LFS or a download script for tools/
`tools/` holds the ARM toolchain, SCons, OpenOCD bits and the logic analyzer AppImage, which makes
the repository heavy to clone.
- Option 1: Git LFS for `tools/**` (needs rewriting history to shrink existing clones).
- Option 2: keep `tools/` out of git and add `scripts/fetch_tools.sh` that downloads pinned versions
  and checks their SHA-256; `build.sh` already falls back to tools on PATH.

## Bench station (hardware learning track)
One desk setup that uses every part on hand and most H743 peripherals. Nucleo-H743ZI is the hub;
the Linux PC builds, flashes and tests. Gear may have sat unused: power each piece alone, then one
bus at a time, with the 8-channel logic analyzer.

### Inventory
| Part | Role |
|------|------|
| Nucleo-H743ZI | Hub: RTOS, drivers, shell |
| DS1302 RTC | Real time (survives power-off with coin cell); **3-wire bit-bang** (`CLK`, `DAT`, `RST`), not I2C |
| 16-pin LED array | Binary clock / CPU bar / sweep; **direct GPIO** + series resistors (~220–470 Ω, ~5 mA each) |
| 1602 LCD keypad shield | Local UI; HD44780 on GPIO, buttons on A0 (ADC) |
| Arduino Uno | Programmable fake I2C and SPI device for driver tests (5 V → level shifter) |
| 8-ch level shifter | Nucleo 3.3 V ↔ Uno 5 V |
| M5StickC Plus2 | Wi-Fi bridge, IMU, buzzer; UART to Nucleo (both 3.3 V) |
| USB-UART adapter | Second PC link / later bootloader path |
| Logic analyzer 24 MHz 8 CH | Capture and decode I2C/SPI/UART/DS1302; `sigrok-cli` on the PC |
| TP-Link TL-WR845N | LAN for Nucleo Ethernet; PC (and Pi) on Wi-Fi or another LAN port |
| Raspberry Pi 4B | Second Linux host on the LAN (**needs a microSD**; unusable without storage) |

### Wiring cautions
- Shield **A0**: button ladder can put 5 V on the ADC pin; power the ladder from 3.3 V or add a divider.
- Shield **D10**: leave as input on many of these shields (backlight short if driven high).
- LCD shield takes Arduino D4–D10 and A0; put DS1302 and the 16 LEDs on **Zio / morpho** pins. Write a pin map in `docs/` before wiring.
- Uno always through the level shifter; M5StickC and DS1302 are 3.3 V direct.

### Stages (order)
Board-local first, then buses, then network. Each stage should work alone.

1. **Timer + 16 LEDs** — counter, PWM brightness; then timer-triggered DMA to GPIO BSRR (no CPU for patterns).
2. **DS1302** — bit-bang 3-wire; shell `time` / `time set`; capture with the analyzer.
3. **Internal RTC (LSE)** — compare with the DS1302; backup domain / drift.
4. **LCD + ADC** — time and status on the 1602; buttons with debounce (after the A0 fix).
5. **I2C (+ DMA later)** — Nucleo ↔ Uno as a fake sensor (timeouts, NACKs); DS1302 is not I2C.
6. **SPI (+ DMA later)** — Nucleo ↔ Uno as an SPI device; same test pattern as I2C.
7. **EXTI + input capture** — user button; measure DS1302 / LSE accuracy with a timer.
8. **DAC** — generate a voltage or tone; Uno ADC checks it (board checks board).
9. **UART2/4 + DMA + CRC** — framed protocol to M5StickC and/or USB-UART; Wi-Fi shell bridge.
10. **IWDG** — see [Watchdog](#watchdog-iwdg1); feed from a heartbeat task.
11. **Flash** — save settings; later UART bootloader.
12. **USB OTG FS** — CDC serial to the PC without the adapter.
13. **Caches / MPU** — enable I/D-cache; clean/invalidate for DMA buffers.
14. **Ethernet + lwIP** — Nucleo RJ45 into TL-WR845N LAN; DHCP, ping, TCP shell, UDP status stream.
15. **Pi 4B** — after a microSD: second host on the modem LAN for ETH tests, `sigrok`, remote shell.
16. Stretch: tiny HTTP status page; M5 on the WR845N Wi-Fi mirroring Nucleo status.

### PC / HIL testing
- Flash Nucleo (and later Uno / ESP32) from one script where useful.
- Python drives the shell and makes the Uno answer correctly, late, or wrongly; checks driver behaviour.
- `sigrok-cli` + the analyzer checks bus timing and bytes automatically.

Related: [DMA](../src/bsp/h7/dma.md), DMA memory-to-memory copy (above), Watchdog, DO-178C coverage work.

## Ideas for later
- RTOSes: μC/OS-III, ThreadX, Zephyr, Mynewt ([comparison](https://en.wikipedia.org/wiki/Comparison_of_real-time_operating_systems)).
- Build and debug: RTOS simulator, target DLL, event-driven PC testing, Emacs + GDB, trace support, debugging from an IDE, named pipe for HAL simulation.
- Firmware: bootloader over UART, USB, SPI and I2C; a serial protocol to the PC; C++.
- Peripherals: GPIO and UART are started (drivers in `src/bsp/h7/drv/`), and the console UART transmits and receives by DMA (`src/bsp/h7/dma.md`). Bench-station track (above): timer, DS1302, I2C/SPI via Uno, ADC, DAC, EXTI, internal RTC, Ethernet (TL-WR845N), CRC, USB, flash, watchdog, cache, hardware semaphore, TCM.
- PC tools: symbol viewer, parameter viewer, Wireshark plugin to sniff the link, a GUI over a named pipe to visualize, a binary flasher over the bootloader.
