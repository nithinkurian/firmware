# Roadmap

Single plan of next actions (ordered by what you can do first), then detail for pending rows.
Wiring pin map (no plan text): [Bench station](guides/bench_station.md).
Finished checks and kit notes: [Done](#done).

## Plan
**Order rule:** do-now work first; then Fri/Sat deliveries; then morpho LED bring-up; then later firmware.

**Constraints:** soldering iron + multi-row tray arriving **Friday**; morpho berg strips arriving **Saturday**; breadboard + Duponts + Ethernet cables on hand; no perfboard; CN11/CN12 bare until headers soldered.

| # | Action | Status |
|---|--------|--------|
| 1 | Flash BeagleBone Black on 16 GB µSD | Pending — can do now |
| 2 | Flash Raspberry Pi 4B on 32 GB µSD | Pending — can do now |
| 3 | Join WR845N LAN (PC / BBB / Pi) | Pending — can do now |
| 4 | Add coding standard doc | Pending — can do now |
| 5 | Add cppcheck to CI | Pending — can do now |
| 6 | Add MISRA checks to CI | Pending — can do now |
| 7 | Enforce no allocation after init | Pending — can do now |
| 8 | Buy DS1302 coin cell | Later |
| 9 | Receive soldering iron | Pending — Friday |
| 10 | Receive multi-row tray | Pending — Friday |
| 11 | Receive morpho berg strips (CN11 + CN12) | Pending — Saturday |
| 12 | Place tray + PC + Nucleo + ST-LINK | Pending — after 10 |
| 13 | Set up breadboard for LEDs | Pending — after 12 (or prep now) |
| 14 | Solder morpho headers on CN11/CN12 | Pending — after 9 + 11 |
| 15 | Wire one LED on bit 0 | Pending — after 14 |
| 16 | Run `leds 0x1` | Pending — after 15 |
| 17 | Run `leds sweep` | Pending — after 16 (full bank wired) |
| 18 | Firmware stage 1: LED PWM | Pending — after 17 |
| 19 | Firmware stage 1: LED BSRR DMA | Pending — after 18 |
| 20 | Firmware stage 2: DS1302 | Pending — after 14 |

Skip buying more SBCs until 1 or 2 succeeds. Stages 3–16: [Firmware stages](#firmware-stages).

## Detailed actions (pending)
How to do each open Plan row.

### 1 — BBB on 16 GB
Write a BeagleBone image to the **16 GB** card; boot BBB from it.

### 2 — Pi on 32 GB
Write a Raspberry Pi OS image to the **32 GB** card; boot Pi 4B from it.

### 3 — WR845N LAN
Join PC (and BBB/Pi when flashed) to the WR845N Wi‑Fi/LAN; confirm DHCP address (`ip addr` / router client list). Ethernet cables on hand.

### 4 — Coding standard
Short project coding-standard doc (DO-178C-style practices; no requirement IDs yet).

### 5 — cppcheck in CI
Run cppcheck in GitHub Actions; fail the job on findings you care about.

### 6 — MISRA in CI
MISRA (or subset) checks in CI alongside or after cppcheck.

### 7 — No allocation after init
Policy + review/CI guard: heap alloc only before scheduler start / app init complete.

### 8 — DS1302 coin cell
Buy when ready for stage 2 RTC keep-alive. Not a blocker for 1–17.

### 9 — Soldering iron
Replacement arriving **Friday**. Needed before 14.

### 10 — Multi-row tray
Arriving **Friday**. One home for Nucleo, breadboard, Duponts, modules (keep 3.3 V apart from Uno / 5 V).

### 11 — Morpho berg strips
Male pin headers for **both** CN11 and CN12. Arriving **Saturday**.

### 12 — Place bench core
On the tray (10): Nucleo + ST-LINK USB + room for the breadboard; LCD stays off the stack; BBB/Pi aside.

### 13 — Breadboard for LEDs
One rail GND; space for 16 LEDs per [pin map](guides/bench_station.md) (final Morpho wiring after 14).

### 14 — Solder morpho headers
Iron (9) + berg strips (11); solder CN11 and CN12.

### 15 — First LED on bit 0
PE1 / CN11 pin 61 → LED → GND ([pin map](guides/bench_station.md)). No series R (your LEDs).

### 16 — `leds 0x1`
Shell or GUI: only bit 0 lit.

### 17 — `leds sweep`
Shell or GUI: each of 16 LEDs in turn (wire the rest of the bank first).

### 18 — LED PWM
After GPIO bank works: timer PWM on the LED pins (or a subset). Pins: [bench_station.md](guides/bench_station.md).

### 19 — LED BSRR DMA
After PWM: DMA-driven GPIO BSRR updates for the bank.

### 20 — DS1302
Bit-bang CLK/DAT/RST on PD3/PD4/PD7; read/set time. Needs morpho (14). Pins: [bench_station.md](guides/bench_station.md).

## Inventory
| Part | Role | Status |
|------|------|--------|
| Nucleo-H743ZI | Hub | Load/UART/`led`/`tasks` OK; morpho headers pending |
| DS1302 | 3-wire RTC | Physically OK; **3.3 V only** |
| 16 LEDs (no series R needed) | `leds` | FW done; HW pending |
| Breadboard + Duponts | Wiring | On hand |
| Ethernet cables | LAN | On hand |
| 1602 LCD shield | UI + A0 | Damaged (backlight only; contrast pot no effect) |
| Arduino Uno | Fake I2C/SPI | Blink OK |
| Level shifter | 3.3 ↔ 5 V | |
| M5StickC Plus2 | UART / Wi-Fi | USB-C OK; display on; **3.3 V** UART later |
| MPU/ITG IMU | I²C | Physically OK; **3.3 V only** |
| Push buttons | EXTI | Continuity OK |
| USB-UART | Second link | |
| Logic analyzer | Capture | Saleae / fx2lafw OK (`./build.sh analyzer`, `sigrok-cli --scan`) |
| WR845N | LAN | Wi‑Fi SSID visible |
| BeagleBone Black | 2nd host | **µSD 16 GB** |
| Pi 4B | 2nd host | **µSD 32 GB** |
| µSD 16 GB | BBB boot | OK (PC write test) |
| µSD 32 GB | Pi boot | OK (PC write test) |
| USB reader + SD adapter | PC ↔ cards | |

## Firmware stages
1. LEDs — GPIO/`leds` done → PWM (18) → BSRR DMA (19)  
2. DS1302 (20)  
3. LSE RTC  
4. LCD + ADC  
5. I2C (Uno / IMU)  
6. SPI  
7. EXTI  
8. DAC  
9. UART / M5  
10. IWDG (already in tree; exercise on bench)  
11. Flash  
12. USB CDC  
13. Cache / MPU  
14. ETH / lwIP  
15. BBB + Pi on LAN  
16. Stretch: HTTP / M5 Wi-Fi  

## Software ideas
Not in the Plan table yet.

### Idle task sleeps with WFI
The custom RTOS idle task is a busy `while(1);`. Using `__asm volatile("wfi")` in the loop stops the
core until the next interrupt (SysTick at the latest), which is the standard idle pattern and saves power.
- `src/os/rtos/task_scheduler.c`, `idle_task()`.
- FreeRTOS does the same through `configUSE_IDLE_HOOK` / `vApplicationIdleHook()` or tickless idle.
- Debugging note: on some parts WFI stops the debug clock; the H7 keeps the debugger connected
  if `DBGMCU->CR` has DBGSLEEP_D1 set (OpenOCD sets it on reset init).

### Shell extras
Shell exists (`help`, `tasks`, `led`, `leds`, `fault`, `errors`, `status`, `reset` — [Console](guides/console.md#shell-commands)). Possible adds:
- `demo fpu`, `log <level>`, `mco2`, `heap` (FreeRTOS free heap).
- Board-side line editing (backspace, history) would need echo the tools don't expect today.

### DMA memory-to-memory copy
The console UART already uses DMA (`src/bsp/h7/dma.md`). A copy with no peripheral learns the rest:
- `DIR` = 10 (memory to memory): `PAR` source, `M0AR` destination, `PINC`/`MINC`; no DMAMUX request; FIFO required.
- `src/bsp/h7/dma_copy.c` on DMA2 stream 0, two 16 KB buffers in AXI SRAM, `hal_demo_dma_copy()`.
- Shell `copy [bytes]`: DWT cycles / MB/s for `memcpy` vs DMA variants; CPU loop progress while DMA runs.
- Exercises: DTCM source (transfer error), non-multiple-of-4 length, SRAM1 vs AXI SRAM.

### Git LFS or a download script for tools/
`tools/` holds the ARM toolchain, SCons, OpenOCD bits and the logic analyzer AppImage (heavy clone).
- Option 1: Git LFS for `tools/**` (needs history rewrite to shrink existing clones).
- Option 2: keep `tools/` out of git; `scripts/fetch_tools.sh` downloads pinned versions + SHA-256; `build.sh` already falls back to PATH.

## Ideas for later
- RTOSes: μC/OS-III, ThreadX, Zephyr, Mynewt ([comparison](https://en.wikipedia.org/wiki/Comparison_of_real-time_operating_systems)).
- Build and debug: RTOS simulator, target DLL, event-driven PC testing, Emacs + GDB, trace support, IDE debugging, named pipe for HAL simulation.
- Firmware: bootloader over UART, USB, SPI and I2C; a serial protocol to the PC; C++.
- PC tools: symbol viewer, parameter viewer, Wireshark plugin, GUI over a named pipe, binary flasher over the bootloader.

## Done
- Boards: STM32H743ZI Nucleo-144, PC (x86_64 host).
- RTOS backends: custom RTOS, FreeRTOS, pthread (PC), behind one API (`src/os/include/rtos.h`).
- RTOS features: task notification, queue, software timer, counting and binary semaphores, mutex (no priority inheritance in the custom RTOS), delay, delay until, task priorities (custom RTOS and FreeRTOS), stack high-water marks and an overflow canary.
- Firmware: HAL between application and board, clock setup (HSI or PLL1 400 MHz), fault handlers with a decodable dump, IWDG1 (~2 s, fed by blink; `DEMO=watchdog`).
- Drivers: one lifecycle for all (`src/services/driver.c`), used by the console UART (RX ring + shell), semihosting, SWO and the GPIO pins.
- Log output chosen at build time with `LOG_OUT=uart|semi|swo`, one image per target (semihosting and SWO not yet tested on the board).
- Build and tools: SCons, flashing and debugging through OpenOCD and GDB, UART / semi / SWO consoles, fault decoder, web GUI, CI on GitHub Actions.
- Coverage: PC `./build.sh test coverage` / `coverage pc`; on-target Dump board (in-RAM bundle + GDB memory dump — [Coverage](guides/coverage.md)).
- Bench GPIO stage 1 firmware: shell / GUI `leds` (hardware after morpho headers).
- µSD labeled: 16 GB → BBB, 32 GB → Pi; PC FAT32 write OK.
- Part checks: Uno blink; LCD shield damaged; DS1302 + IMU physically OK (3.3 V); M5StickC USB-C + display OK; buttons continuity OK; Saleae LA OK; WR845N Wi‑Fi SSID up; Nucleo load + UART banner + `led`/`tasks` OK.
- On hand: breadboard, Duponts, Ethernet cables; LED series resistors not needed.
- Arriving: iron + multi-row tray Friday; morpho berg strips Saturday.
