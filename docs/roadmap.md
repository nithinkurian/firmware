# Roadmap

What the project does today, what is next, and ideas for later.

## Done
- Boards: STM32H743ZI Nucleo-144, PC (x86_64 host).
- RTOS backends: custom RTOS, FreeRTOS, pthread (PC), behind one API (`src/os/include/rtos.h`).
- RTOS features: task notification, queue, software timer, counting and binary semaphores, mutex (no priority inheritance in the custom RTOS), delay, delay until, task priorities (custom RTOS and FreeRTOS), stack high-water marks and an overflow canary.
- Firmware: HAL between application and board, clock setup (HSI or PLL1 400 MHz), fault handlers with a decodable dump, IWDG1 (~2 s, fed by blink; `DEMO=watchdog`).
- Drivers: one lifecycle for all (`src/services/driver.c`), used by the console UART, semihosting, SWO and the GPIO pins.
- Log output chosen at build time with `LOG_OUT=uart|semi|swo`, one image per target (semihosting and SWO not yet tested on the board).
- Build and tools: SCons, flashing and debugging through OpenOCD and GDB, UART, semihosting and SWO consoles with logs, fault decoder, web GUI, CI on GitHub Actions.

## Next
In this order:

### Do next — bench (hardware)
Constraints today: **soldering iron not working**; **no perfboard / dotted PCB**; **no dedicated bench base** yet; Nucleo **CN11/CN12 are bare holes**. Pin map: [Bench station](guides/bench_station.md). Detail below.

1. **Check what you already have** — µSD cards on the PC (reader + adapter); continuity on buttons; Uno USB blink; IMU labeling (3.3 V only); inventory tick-boxes in [Bench station](#bench-station-hardware-learning-track).
2. **Check Nucleo without morpho** — `./build.sh` load + UART: boot banner, on-board `led` / `tasks` (no CN11 needed).
3. **Buy / fix the blockers** — working iron (repair or cheap replacement); **male morpho headers** CN11+CN12; **solderless breadboard** (not perfboard); Dupont M–F / M–M; LED resistors if missing; a **tray or mat** as the bench base.
4. **Assemble a minimal bench** — tray + PC + Nucleo + ST-LINK USB; breadboard for LEDs; leave LCD unstacked.
5. **Solder morpho headers** — then one LED on bit 0; `leds 0x1` / `leds sweep`.
6. **Bring up hosts in parallel** — flash BBB then Pi from a PC-proven µSD; join WR845N when useful.
7. **Continue firmware stages** — PWM / BSRR DMA, DS1302, LCD, I²C (Uno and/or IMU), … (stage list below).

### Do next — software
1. **DO-178C-style practices** (no requirement IDs for now): coding standard, cppcheck + MISRA in CI, no allocation after init. **Coverage done:** PC `./build.sh test coverage` / `coverage pc`; on-target Dump board (in-RAM bundle + GDB memory dump — [Coverage](guides/coverage.md)).

## Idle task sleeps with WFI
The custom RTOS idle task is a busy `while(1);`. Using `__asm volatile("wfi")` in the loop stops the
core until the next interrupt (SysTick at the latest), which is the standard idle pattern and saves power.
- `src/os/rtos/task_scheduler.c`, `idle_task()`.
- FreeRTOS does the same through `configUSE_IDLE_HOOK` / `vApplicationIdleHook()` or tickless idle.
- Debugging note: on some parts WFI stops the debug clock; the H7 keeps the debugger connected
  if `DBGMCU->CR` has DBGSLEEP_D1 set (OpenOCD sets it on reset init).

## Watchdog (IWDG1)
Done: `hal_watchdog_start` / `feed` (`src/bsp/h7/hal_watchdog.c`), ~2 s IWDG1, freeze while halted
(`DBGMCU->APB4FZ1` DBG_IWDG1), fed from `led_blink_task`, `DEMO=watchdog` stops feeding after 10 s
(see [Demos](guides/demos.md)).

## UART receive and a command shell
Done: interrupt-driven RX into a ring buffer per instance (RX FIFO threshold and receiver timeout),
`driver_read`, an `on_receive` callback that wakes the `console` task with a task notification, and
a shell in `app/shell.c` (`help`, `tasks`, `led`, `fault`, `errors`, `status`, `reset`; board gcov
dump is host **Dump board**, not a shell command — see [Console](guides/console.md#shell-commands)).
`scripts/uart.py` and the GUI send typed lines. Ideas:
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
Nucleo-H743ZI = MCU hub; PC builds/flashes; BBB and Pi = optional second LAN hosts. Pin map:
[Bench station](guides/bench_station.md). Ordered actions live under [Next](#next); this section is the
checklist, shopping list, and layout once you start.

### Constraints (current)
- Soldering iron **not working** → fix or replace before morpho headers; no reliable LED wiring until then.
- **No perfboard / dotted PCB** → use a **solderless breadboard** for LEDs, resistors, DS1302, buttons.
- **No bench base yet** → start with any stiff tray or anti-static mat; keep Nucleo / 5 V / 3.3 V zones separate.
- Nucleo **CN11/CN12 = holes only** → need soldered male headers (loose Duponts in bare holes are not a plan).

### Check existing components (do this first — no iron, no bench)
Tick when done. Quarantine failures.

| # | Check | Pass if |
|---|--------|---------|
| 1 | µSD 16 / 32 / 256 GB in USB reader or SD adapter on PC | `lsblk` (or Disks) shows size; card is writable (create a small file) |
| 2 | Same cards: note brand/size; mark any read-only or missing | Written on tape on the card |
| 3 | BeagleBone Black + 5 V power, no card | Power LED behaviour documented; then retry with a PC-written image on 32 GB |
| 4 | Raspberry Pi 4B | Powers up; needs a proven µSD before LAN tests |
| 5 | Arduino Uno on PC USB | IDE sees port; stock blink runs |
| 6 | Level shifter, LCD shield, DS1302, IMU, M5, buttons | Visual: no cracked boards; IMU/DS1302/M5 are **3.3 V only**; buttons beep on continuity |
| 7 | Logic analyzer + PC | AppImage / `sigrok-cli` lists the device (or note driver gap) |
| 8 | WR845N | Powers; LAN/Wi-Fi clients get addresses |
| 9 | Nucleo ST-LINK USB (on-board LEDs only) | OpenOCD + load; UART boot banner; `led` / `tasks` — **no morpho** |
| 10 | Bench LED firmware | Already in tree (`leds`); hardware check waits on headers |

### Buy / fix (one small order)
**Must have before morpho work**
1. Working **soldering iron** (repair current or buy a basic one) + solder.
2. **Male pin headers** 2.54 mm for CN11 and CN12 (full rows).
3. **Solderless breadboard** (replaces dotted PCB for this project).
4. **Dupont** M–F and M–M jumpers.
5. LED **series resistors** ~220–470 Ω × 16 if not already stocked.
6. **Tray or mat** as the bench base.

**Nice soon**
- Coin cell for DS1302; Ethernet patch cables; spare µSD only if 16/32 GB both fail.

**Skip for now**
- Another SBC; perfboard; extra MCU boards until BBB or Pi boots from a tested card.

### Assemble the bench (after buy/fix)
1. Tray/mat down; PC + ST-LINK USB on one side; WR845N on the other.
2. Fix Nucleo on the tray; **solder morpho headers**; leave Zio clear (no LCD until stage 4).
3. Breadboard next to CN11: resistors + LEDs (bits 0..15 per pin map); later DS1302 / buttons on the same board.
4. 5 V pocket: Uno + level shifter only.
5. 3.3 V pocket: DS1302, IMU, M5, extra buttons; common GND with Nucleo.
6. BBB/Pi off to the side; flash cards only via the PC reader until an image boots.

### Inventory
| Part | Role | Status |
|------|------|--------|
| Nucleo-H743ZI | Hub | Morpho holes — headers pending |
| DS1302 | 3-wire RTC | Untested on bus |
| 16 LEDs + resistors | `leds` bank | FW done; HW pending headers |
| 1602 LCD shield | UI + A0 | Untested; A0 5 V caution |
| Arduino Uno | Fake I2C/SPI | Check USB blink |
| Level shifter | 3.3 ↔ 5 V | |
| M5StickC Plus2 | UART / Wi-Fi | 3.3 V |
| MPU/ITG IMU | Real I²C | 3.3 V |
| Push buttons | Extra EXTI | Continuity check |
| USB-UART | Second link | |
| Logic analyzer | Capture | |
| WR845N | LAN | |
| BeagleBone Black | 2nd host | Needs good µSD |
| Pi 4B | 2nd host | Needs good µSD |
| µSD 16/32/256 GB | Boot media | Check on PC first |
| USB reader + SD adapter | PC access to cards | |

### Firmware stages (after headers + one LED works)
1. LEDs — GPIO/`leds` done; then PWM; then timer→BSRR DMA.
2. DS1302 — bit-bang; `time` / `time set`; analyzer.
3. Internal RTC (LSE) — compare with DS1302.
4. LCD + ADC — after A0 3.3 V fix; D10 input only.
5. I2C — Uno fake sensor and/or IMU.
6. SPI — Uno device.
7. EXTI / input capture — B1 and spare buttons.
8. DAC — Uno ADC checks.
9. UART2/4 + CRC — M5 / USB-UART.
10. IWDG — already on Nucleo; keep feeding.
11. Flash / later bootloader.
12. USB OTG CDC.
13. Caches / MPU.
14. Ethernet + lwIP → WR845N.
15. BBB and/or Pi on LAN for ETH / `sigrok` / remote shell.
16. Stretch: HTTP status; M5 on Wi-Fi.

### Wiring cautions
- A0 ladder: 3.3 V or divider. D10: do not drive high. LCD on Zio; LEDs/DS1302 on morpho.
- Uno only through level shifter. IMU / DS1302 / M5: 3.3 V. No permanent wiring into bare morpho holes.

Related: [Bench station pin map](guides/bench_station.md), [DMA](../src/bsp/h7/dma.md), Watchdog, DO-178C coverage.

## Ideas for later
- RTOSes: μC/OS-III, ThreadX, Zephyr, Mynewt ([comparison](https://en.wikipedia.org/wiki/Comparison_of_real-time_operating_systems)).
- Build and debug: RTOS simulator, target DLL, event-driven PC testing, Emacs + GDB, trace support, debugging from an IDE, named pipe for HAL simulation.
- Firmware: bootloader over UART, USB, SPI and I2C; a serial protocol to the PC; C++.
- Peripherals: GPIO and UART are started (drivers in `src/bsp/h7/drv/`), and the console UART transmits and receives by DMA (`src/bsp/h7/dma.md`). Bench-station track (above): timer, DS1302, I2C/SPI via Uno, ADC, DAC, EXTI, internal RTC, Ethernet (TL-WR845N), CRC, USB, flash, watchdog, cache, hardware semaphore, TCM.
- PC tools: symbol viewer, parameter viewer, Wireshark plugin to sniff the link, a GUI over a named pipe to visualize, a binary flasher over the bootloader.
