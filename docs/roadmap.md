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
1. **DO-178C-style practices** (no requirement IDs for now): a written coding standard, cppcheck with the MISRA addon in CI, no allocation after init. **Coverage done:** PC `./build.sh test coverage` / `coverage pc`, and on-target `COVERAGE=1` h7-rtos via host **Dump board** (in-RAM bundle + GDB `dump binary memory` — not UART shell / fileio; see [Coverage](guides/coverage.md)).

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
One desk setup that uses every part on hand and most H743 peripherals. **Nucleo-H743ZI** is the MCU hub;
the Linux **PC** builds, flashes and tests. Extra Linux boards (**BeagleBone Black**, **Pi 4B**) are
second hosts on the LAN once storage boots. Gear may have sat unused: power each piece alone, then
one bus at a time, with the logic analyzer.

Pin map (before wiring): [Bench station](guides/bench_station.md).

### Inventory (on hand vs planned)
Status is a checklist until each item has passed the bring-up tests below. Update as you verify.

| Part | Role | Notes / status |
|------|------|----------------|
| Nucleo-H743ZI | Hub: RTOS, drivers, shell | **Blocker:** CN11/CN12 morpho are bare holes — solder male headers (or equivalent) before any morpho wiring |
| DS1302 RTC | Wall time (coin cell); 3-wire bit-bang | 3.3 V direct |
| 16-LED array + resistors | Binary clock / bar / `leds` sweep | GPIO firmware committed; **untested** until morpho headers exist |
| 1602 LCD keypad shield | Local UI + A0 buttons | Arduino footprint on Zio; A0 5 V caution |
| Arduino Uno | Fake I2C/SPI device | 5 V → level shifter |
| 8-ch level shifter | Nucleo 3.3 V ↔ Uno 5 V | |
| M5StickC Plus2 | Wi-Fi / UART bridge, buzzer | 3.3 V UART |
| MPU / ITG IMU breakout | Real I²C sensor (SCL/SDA) | Alternative/complement to Uno-as-fake-I2C; 3.3 V |
| Tactile push buttons | Extra EXTI / demo inputs | Bag of 4-leg switches |
| USB-UART adapter | Second PC link / bootloader | |
| Logic analyzer 24 MHz 8 CH | Bus capture; `sigrok-cli` | AppImage under `tools/` |
| TP-Link TL-WR845N | LAN for Nucleo Ethernet | PC / Pi / BBB on Wi-Fi or LAN |
| BeagleBone Black | Second Linux host on LAN | Needs a known-good µSD image |
| Raspberry Pi 4B | Second Linux host on LAN | Needs µSD; unusable without storage |
| µSD 16 / 32 / 256 GB | Boot media for BBB / Pi | Sanity-check on PC first (reader + adapter) |
| USB µSD reader + SD adapter | Flash / test cards from the PC | |

### Immediate buying guide
Buy only what unblocks the next stage; prefer one order.

**Now (unblocks stage 1 and basic wiring)**
- **Male pin headers** for Nucleo ST morpho CN11 and CN12 (2.54 mm, enough pins for both long rows). Without these, LEDs / DS1302 on morpho cannot be connected reliably.
- **Dupont jumper wires** (M–F and M–M), breadboard optional.
- **Series resistors** for the 16 LEDs if not already stocked (~220–470 Ω, one per LED).
- **Soldering**: iron + solder (or a friend/hackspace) for the morpho headers.

**Soon (when starting LCD / Uno / hosts)**
- Coin cell for DS1302 if missing.
- Breadboard + 3.3 V / 5 V clear labeling (or a small PSU with both rails).
- One **known-good µSD** path: keep the 32 GB as primary for BBB or Pi; use 16 GB as spare; park 256 GB for later / bulk storage after it proves writable on the PC.
- Ethernet patch cables (Nucleo ↔ WR845N; BBB/Pi ↔ WR845N).

**Later / optional**
- Female morpho screw-terminal or breakout only if Duponts are painful.
- Extra level-shifter channels if SPI+I2C+UART to 5 V gear pile up.
- Do **not** buy another MCU host until BBB or Pi boots from a tested card.

### Bench assembly (physical layout)
Aim for a stable, labeled desk so stages do not fight each other.

1. **Base:** anti-static mat or wood tray; PC + ST-LINK USB on one side; WR845N on the LAN side.
2. **Nucleo island:** board fixed; **solder morpho headers first**; Zio free for LCD shield later (do not stack LCD until stage 4).
3. **Morpho harness:** short Duponts from CN11/CN12 to a small breadboard strip holding LED resistors + LEDs (and later DS1302). Label bit 0..15 to match [bench_station.md](guides/bench_station.md).
4. **5 V island:** Uno + level shifter; only cross to Nucleo through the shifter.
5. **3.3 V island:** DS1302, IMU, M5StickC, extra buttons — shared GND with Nucleo.
6. **Analyzer:** clips parked on a bus under test (DS1302 or I²C), not permanently on every wire.
7. **Host shelf:** BBB and/or Pi powered separately; Ethernet to WR845N; µSD handled only via PC reader until an image boots.
8. **Cable hygiene:** ST-LINK USB, console UART, and Ethernet stay plugged; jumper experiments stay on morpho/breadboard.

### Bring-up / test plan (all components)
Do these **before** trusting a part in a firmware stage. Tick off in the inventory table.

**A. Storage and hosts (no Nucleo required)**
1. On the PC, use the USB reader / SD adapter: list each µSD (`lsblk` / Disks). Note which mount, capacity, and whether read-only.
2. Write a fresh BBB Debian (or similar) image to the **32 GB** card; try boot on BeagleBone (5 V, Ethernet link LED, SSH or serial).
3. If BBB fails, retry the same image on **16 GB**; quarantine cards that the PC cannot write.
4. Flash Raspberry Pi OS to a proven card; boot Pi 4B; join WR845N LAN; `ping` the PC.
5. Only after one of BBB/Pi boots: use it for later ETH / `sigrok` / remote shell tests.

**B. Nucleo access (blocks all morpho work)**
1. Solder CN11 (and CN12 if needed) male headers; verify continuity from header pin to MCU pad if unsure.
2. `./build.sh` load + UART: boot banner, on-board `led` yellow/blue/red, `tasks`.
3. Wire one bench LED (bit 0 / PE1) + GND; `leds 0x1` then `leds sweep` — first on-hardware check of stage 1 GPIO.

**C. Peripherals alone, then with Nucleo**
1. **Push buttons:** continuity; later EXTI on a free morpho pin (not PC13 — that is B1).
2. **DS1302:** 3.3 V / GND / CLK·DAT·RST per pin map; analyzer decode after stage 2 firmware.
3. **LCD shield:** power alone on 5 V/3.3 V as required; then on Zio with A0 ladder fixed to 3.3 V; leave D10 as input.
4. **Uno:** USB blink sketch; then I²C/SPI slave sketches through level shifter (stages 5–6).
5. **IMU:** 3.3 V + I²C address scan from Nucleo or BBB (`i2cdetect`) once I²C exists; do not 5 V the module.
6. **M5StickC / USB-UART:** loopback or USB console; then USART2 to Nucleo (stage 9).
7. **Logic analyzer:** capture Nucleo USART3 boot line once; then DS1302 / I²C sessions.
8. **WR845N + Nucleo RJ45:** link LEDs; DHCP later with lwIP (stage 14).

**D. Firmware / HIL (after A–C for the parts involved)**
- Flash Nucleo (and later Uno) from one script where useful.
- Python drives the shell; Uno answers correctly / late / wrongly for driver tests.
- `sigrok-cli` checks bus timing automatically.

### Wiring cautions
- Shield **A0**: button ladder can put 5 V on the ADC; power the ladder from 3.3 V or add a divider.
- Shield **D10**: leave as input (backlight short if driven high).
- LCD takes Arduino D4–D10 and A0; LEDs and DS1302 on **morpho** — [pin map](guides/bench_station.md).
- Uno always through the level shifter; M5StickC, DS1302, IMU are 3.3 V direct.
- Morpho holes without headers: do not rely on loose Dupont pins for anything permanent.

### Stages (order)
Board-local first, then buses, then network. Each stage should work alone.

1. **Timer + 16 LEDs** — GPIO bank + shell `leds` committed ([Bench station](guides/bench_station.md)); **hardware TBD** after morpho headers; then PWM; then timer→GPIO BSRR DMA.
2. **DS1302** — bit-bang 3-wire; shell `time` / `time set`; analyzer capture.
3. **Internal RTC (LSE)** — compare with DS1302; backup domain / drift.
4. **LCD + ADC** — 1602 + buttons (after A0 fix); optional extra tactile buttons on EXTI.
5. **I2C (+ DMA later)** — Nucleo ↔ Uno fake sensor **and/or** MPU IMU (timeouts, NACKs); DS1302 is not I2C.
6. **SPI (+ DMA later)** — Nucleo ↔ Uno as SPI device.
7. **EXTI + input capture** — B1 and/or spare buttons; timer accuracy vs DS1302 / LSE.
8. **DAC** — voltage or tone; Uno ADC checks it.
9. **UART2/4 + DMA + CRC** — M5StickC and/or USB-UART; Wi-Fi shell bridge.
10. **IWDG** — done on Nucleo; keep feeding when adding long-blocking work.
11. **Flash** — settings; later UART bootloader.
12. **USB OTG FS** — CDC to the PC without the adapter.
13. **Caches / MPU** — I/D-cache; clean/invalidate for DMA buffers.
14. **Ethernet + lwIP** — Nucleo RJ45 → WR845N; DHCP, ping, TCP shell, UDP status.
15. **BBB and/or Pi** — after a tested µSD: second host on the LAN for ETH tests, `sigrok`, remote shell.
16. Stretch: tiny HTTP status page; M5 on WR845N Wi-Fi mirroring Nucleo status.

Related: [Bench station pin map](guides/bench_station.md), [DMA](../src/bsp/h7/dma.md), DMA memory-to-memory copy (above), Watchdog, DO-178C coverage work.

## Ideas for later
- RTOSes: μC/OS-III, ThreadX, Zephyr, Mynewt ([comparison](https://en.wikipedia.org/wiki/Comparison_of_real-time_operating_systems)).
- Build and debug: RTOS simulator, target DLL, event-driven PC testing, Emacs + GDB, trace support, debugging from an IDE, named pipe for HAL simulation.
- Firmware: bootloader over UART, USB, SPI and I2C; a serial protocol to the PC; C++.
- Peripherals: GPIO and UART are started (drivers in `src/bsp/h7/drv/`), and the console UART transmits and receives by DMA (`src/bsp/h7/dma.md`). Bench-station track (above): timer, DS1302, I2C/SPI via Uno, ADC, DAC, EXTI, internal RTC, Ethernet (TL-WR845N), CRC, USB, flash, watchdog, cache, hardware semaphore, TCM.
- PC tools: symbol viewer, parameter viewer, Wireshark plugin to sniff the link, a GUI over a named pipe to visualize, a binary flasher over the bootloader.
