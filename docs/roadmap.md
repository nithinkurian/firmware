# Roadmap

Single plan of next actions (ordered by what you can do first), then detail for pending rows.
- Pins: [Bench station](guides/bench_station.md)
- LAN / Pi / Nucleo ETH (IPs, SSH, smoke, watcher): [Bench LAN](guides/bench_lan.md)
- Finished work: [Done](#done)

## Plan
**Order rule:** (A) SPI Pi→Nucleo can start **now** (CN7 D13/D12/**D22**/D10, no morpho, no bridge change). (B) Fri/Sat → morpho LEDs → DS1302 / IMU / M5. Pi bench host + CDC + ETH / LAN watcher — [Done](#done) / [Bench LAN](guides/bench_lan.md).

**Roles (fixed):** **Cursor + build stay on the PC.** Pi is the always-on bench host (ST‑LINK USB, user USB/CDC, UART console, LAN watch, ops GUI). Do not move Cursor to the Pi.

**Constraints:** soldering iron + multi-row tray arriving **Friday**; morpho berg strips arriving **Saturday**; breadboard + Duponts + Ethernet cables on hand; no perfboard; CN11/CN12 bare until headers soldered. M5StickC + IMU are **3.3 V only** (no Uno 5 V bus). **USART2 = M5 only**. Two different USB plugs on the Nucleo (do not mix them up):
| Nucleo connector | Goes to | What it is |
|---|---|---|
| **ST‑LINK** micro‑USB | Pi | Debugger SWD + **USART3 VCP** (console) — not the STM32 USB peripheral |
| **User USB** micro‑USB (MCU OTG FS) | Pi | **STM32 USB device** — **CDC ACM** done; DFU/MSC/bulk later |

### A — SPI Pi → Nucleo (can do before morpho)
Zio **CN7** SPI1; same **3.3 V**; **Pi = master**, **Nucleo = slave**; MOSI on **D22/PB5** (not D11 — keeps ETH); **no** solder bridges, **no** morpho yet; **no Arduino Uno**.
| # | Action | Status |
|---|--------|--------|
| 1 | Wire SPI1: Pi → CN7 D13/D12/D22/D10 + GND | Pending |
| 2 | Firmware: SPI1 slave smoke; Pi `spidev` master send/receive | Pending — after 1 |

### B — Morpho / modules (after Fri/Sat kit)
| # | Action | Status |
|---|--------|--------|
| 3 | Buy DS1302 coin cell | Later |
| 4 | Receive soldering iron | Pending — Friday |
| 5 | Receive multi-row tray | Pending — Friday |
| 6 | Receive morpho berg strips (CN11 + CN12) | Pending — Saturday |
| 7 | Place tray + Nucleo + Pi; ST‑LINK USB → **Pi** | Pending — after 5 |
| 8 | Set up breadboard for LEDs | Pending — after 7 (or prep now) |
| 9 | Solder morpho headers on CN11/CN12 | Pending — after 4 + 6 |
| 10 | Wire one LED on bit 0 | Pending — after 9 |
| 11 | Run `leds 0x1` | Pending — after 10 |
| 12 | Run `leds sweep` | Pending — after 11 (full bank wired) |
| 13 | Firmware: LED PWM | Pending — after 12 |
| 14 | Firmware: LED BSRR DMA | Pending — after 13 |
| 15 | Firmware: DS1302 | Pending — after 9 |
| 16 | Wire IMU on I2C1 (3.3 V) | Pending — after 9 |
| 17 | Firmware: I2C + IMU read | Pending — after 16 |
| 18 | Wire M5StickC on **USART2** (3.3 V) | Pending — after 9 |
| 19 | Firmware: UART link Nucleo ↔ M5 | Pending — after 18 |
| 20 | Stretch: M5 Wi‑Fi ↔ Nucleo/Pi | Pending — after 19 |

**Next:** **#1–2** SPI Pi→Nucleo anytime; Fri/Sat kit → morpho **#4–12**. Stages: [Firmware stages](#firmware-stages).

## Detailed actions (pending)
How to do each open Plan row.

### 1 — Wire SPI1 Pi → Nucleo
Full table: [Bench station — SPI1](guides/bench_station.md#spi1--pi-master--nucleo-slave-zio-cn7-plan-12).

Wire: Pi pin23→**D13** (SCK/PA5), pin21→**D12** (MISO/PA6), pin19→**D22** (MOSI/PB5), pin24 CE0→**D10** (CS/PD14), GND↔GND. **Skip D11** (ETH). No solder bridges, no morpho. **3.3 V only.** Keep ST‑LINK + user USB as today.

### 2 — SPI smoke (Pi master, Nucleo slave)
Firmware: SPI1 **slave** — SCK PA5, MISO PA6, MOSI **PB5**, NSS PD14; echo or shell dump. Pi: `dtparam=spi=on`, `/dev/spidev0.0` write/read. Start slow (≤1 MHz).

### 3 — DS1302 coin cell
Buy when ready for DS1302 keep-alive. Not a blocker for #10–12.

### 4 — Soldering iron
Replacement arriving **Friday**. Needed before 9.

### 5 — Multi-row tray
Arriving **Friday**. One home for Nucleo, breadboard, Duponts, modules (keep 3.3 V apart from Uno / 5 V).

### 6 — Morpho berg strips
Male pin headers for **both** CN11 and CN12. Arriving **Saturday**.

### 7 — Place bench core
On the tray (5): Nucleo + room for breadboard; **Pi beside**; ST‑LINK USB into the **Pi**, not the PC.

### 8 — Breadboard for LEDs
One rail GND; space for 16 LEDs per [pin map](guides/bench_station.md) (final Morpho wiring after 9).

### 9 — Solder morpho headers
Iron (4) + berg strips (6); solder CN11 and CN12.

### 10 — First LED on bit 0
PE1 / CN11 pin 61 → LED → GND ([pin map](guides/bench_station.md)). No series R (your LEDs).

### 11 — `leds 0x1`
Shell or GUI: only bit 0 lit.

### 12 — `leds sweep`
Shell or GUI: each of 16 LEDs in turn (wire the rest of the bank first).

### 13 — LED PWM
After GPIO bank works: timer PWM on the LED pins (or a subset). Pins: [bench_station.md](guides/bench_station.md).

### 14 — LED BSRR DMA
After PWM: DMA-driven GPIO BSRR updates for the bank.

### 15 — DS1302
Bit-bang CLK/DAT/RST on PD3/PD4/PD7; read/set time. Needs morpho (9). Pins: [bench_station.md](guides/bench_station.md).

### 16 — Wire IMU (I2C1)
MPU/ITG on **I2C1** PB8 SCL / PB9 SDA, **3.3 V** direct (not through the Uno 5 V path). Pins: [bench_station.md](guides/bench_station.md). Needs morpho (9) or Zio headers if already usable for those pins.

### 17 — Firmware: I2C + IMU
Bring up I2C1 HAL; whoami / sample read from the IMU; shell e.g. `imu` for raw or scaled axes. Uno as a second I2C peer (via level shifter) can follow once this works — not required for SPI Pi→Nucleo.

### 18 — Wire M5StickC (USART2)
M5 **3.3 V** UART on PD5 TX / PD6 RX (CN9 D53/D52). Common GND; no 5 V on those lines. Pins: [bench_station.md](guides/bench_station.md). Do **not** use USART2 for the Pi — Pi uses ST‑LINK VCP (USART3) and/or CDC. Extra morpho UART only if PC and Pi both need a console at once.

### 19 — Firmware: Nucleo ↔ M5 UART
USART2 driver + a tiny line protocol (or raw echo); M5 sketch prints what it gets / sends a button event. Shell e.g. `m5` to send a test line.

### 20 — Stretch: M5 Wi‑Fi
M5 joins Kottarathil; talk to Nucleo `.61` and/or Pi `.60` over Wi‑Fi (HTTP or UDP). Optional after #19; can wait behind LED PWM/DMA if time is short.

## Inventory
| Part | Role | Status |
|------|------|--------|
| Nucleo-H743ZI | Hub | Load/UART/`led`/`tasks` OK; ETH ping + HTTP OK; morpho headers pending |
| DS1302 | 3-wire RTC | Physically OK; **3.3 V only**; plan #15 |
| 16 LEDs (no series R needed) | `leds` | FW done; HW pending (#10–14) |
| Breadboard + Duponts | Wiring | On hand |
| Ethernet cables | LAN | On hand |
| Arduino Uno | Fake I2C/SPI | Blink OK; **later** (level shifter) — not SPI Pi→Nucleo |
| Level shifter | 3.3 ↔ 5 V | For Uno only |
| M5StickC Plus2 | UART / Wi-Fi | USB-C + display OK; plan #18–20; **3.3 V** |
| MPU/ITG IMU | I²C | Physically OK; plan #16–17; **3.3 V only** |
| Push buttons | EXTI | Continuity OK; firmware stage later |
| USB-UART | Second link | Optional beside ST-LINK VCP / CDC |
| Logic analyzer | Capture | Saleae / fx2lafw OK (`./build.sh analyzer`) |
| WR845N | Bench extender | Done enough (LAN/ETH) |
| Pi 4B | Bench host / watcher / SPI master | Done host path — [Bench LAN](guides/bench_lan.md); SPI plan #1–2 |
| µSD (Pi) | Pi boot | Lite 64-bit; Imager via `./build.sh imager` |
| USB reader + SD adapter | PC ↔ cards | |

## Firmware stages
1. LEDs — GPIO/`leds` done (HW morpho: plan #10–12; PWM/DMA #13–14)  
2. ETH / ARP+ICMP+HTTP — Done ([Bench LAN](guides/bench_lan.md))  
3. Pi LAN watcher — Done ([Bench LAN](guides/bench_lan.md))  
4. Pi bench host (ST‑LINK USB + UART + ops GUI) — Done  
5. STM32 user USB → Pi + CDC — Done  
6. SPI Pi master → Nucleo slave (CN7 D13/D12/D22/D10) — plan #1–2  
7. DS1302 — plan #15  
8. I2C + IMU — plan #16–17 (Uno I2C/SPI after, with shifter)  
9. UART + M5 (USART2) — plan #18–19  
10. Stretch: M5 Wi‑Fi — plan #20  
11. LSE RTC  
12. EXTI (buttons)  
13. DAC  
14. IWDG (already in tree; exercise on bench)  
15. Flash  
16. Cache / MPU  

## Software ideas
Not all are in the Plan table yet.

### SPI Pi master → Nucleo slave
Preferred for learning: Pi **`spidev` master**; STM32 SPI1 **slave**. Wire CN7 **D13/D12/D22/D10** (MOSI = **D22/PB5**, not D11). Same 3.3 V. (Pi-as-slave is awkward — skip it.)

### Idle task sleeps with WFI
The custom RTOS idle task is a busy `while(1);`. Using `__asm volatile("wfi")` in the loop stops the
core until the next interrupt (SysTick at the latest), which is the standard idle pattern and saves power.
- `src/os/rtos/task_scheduler.c`, `idle_task()`.
- FreeRTOS does the same through `configUSE_IDLE_HOOK` / `vApplicationIdleHook()` or tickless idle.
- Debugging note: on some parts WFI stops the debug clock; the H7 keeps the debugger connected
  if `DBGMCU->CR` has DBGSLEEP_D1 set (OpenOCD sets it on reset init).

### Shell extras
Shell exists (`help`, `tasks`, `led`, `leds`, `fault`, `errors`, `status`, `eth`, `reset` — [Console](guides/console.md#shell-commands)). Possible adds:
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
- **USB DFU / bulk / MSC** on user USB (after CDC); DFU needs a bootloader — OpenOCD/ST‑LINK stays the daily flash path.
- Arduino Uno on I2C/SPI **via level shifter** (after IMU / after SPI Pi→Nucleo learning).
- RTOSes: μC/OS-III, ThreadX, Zephyr, Mynewt ([comparison](https://en.wikipedia.org/wiki/Comparison_of_real-time_operating_systems)).
- Build and debug: RTOS simulator, target DLL, event-driven PC testing, Emacs + GDB, trace support, IDE debugging, named pipe for HAL simulation.
- Firmware: bootloader over UART, USB, SPI and I2C; a serial protocol to the PC; C++.
- PC tools: symbol viewer, parameter viewer, Wireshark plugin, GUI over a named pipe, binary flasher over the bootloader.
- Full lwIP / DHCP / UDP (current stack is ARP + ICMP + tiny TCP/HTTP only).

## Done
How-to for LAN/Pi (IPs, `ssh-copy-id`, `pi-static`, `pi-smoke`, watcher log): **[Bench LAN](guides/bench_lan.md)** — do not duplicate those steps here.

- Boards: STM32H743ZI Nucleo-144, PC (x86_64 host).
- RTOS backends: custom RTOS, FreeRTOS, pthread (PC), behind one API (`src/os/include/rtos.h`).
- RTOS features: task notification, queue, software timer, counting and binary semaphores, mutex (no priority inheritance in the custom RTOS), delay, delay until, task priorities (custom RTOS and FreeRTOS), stack high-water marks and an overflow canary.
- Firmware: HAL between application and board, clock setup (HSI or PLL1 400 MHz), fault handlers with a decodable dump, IWDG1 (~2 s, fed by blink; `DEMO=watchdog`).
- Drivers: one lifecycle for all (`src/services/driver.c`), used by the console UART (RX ring + shell), USB CDC, semihosting, SWO and the GPIO pins.
- Log output chosen at build time with `LOG_OUT=uart|semi|swo|cdc`, one image per target (semihosting and SWO not yet tested on the board; CDC verified on Pi as `/dev/ttyACM1`).
- Build and tools: SCons, flashing and debugging through OpenOCD and GDB, UART / semi / SWO consoles, fault decoder, web GUI, CI on GitHub Actions.
- Coverage: PC `./build.sh coverage pc`; on-target dump + board report — [Coverage](guides/coverage.md).
- Bench GPIO stage 1 firmware: shell / GUI `leds` (hardware after morpho headers).
- Part checks: Uno blink; DS1302 + IMU physically OK (3.3 V); M5StickC USB-C + display OK; buttons continuity OK; Saleae LA OK; WR845N up; Nucleo load + UART + `led`/`tasks` OK.
- On hand: breadboard, Duponts, Ethernet cables; LED series resistors not needed.
- Arriving: iron + multi-row tray Friday; morpho berg strips Saturday.
- Coding standard + CI static analysis (cppcheck, MISRA subset) + no RTOS heap alloc after `run_scheduler()` (`rtos_end_init_phase`).
- **Bench LAN (former #1–5, #19–20):** Nucleo `.61` ping/HTTP OK; Pi eth `.60` + wifi `.4` static; `ssh-copy-id` + `pi-smoke` / `pi-smoke install` (`~/bench_watch.log`). Details: [Bench LAN](guides/bench_lan.md).
- **Pi bench host (former #26–32):** ST‑LINK USB on Pi; OpenOCD + VCP; PC build → load via SSH; `uart.py` / shell on Pi; remote GDB (`pi-openocd` / `pi-debug`); ops GUI (`pi-ops-gui`); Pi GUI Load + PC GUI ST-LINK host = Pi.
- **User USB + CDC (former #33–35):** Nucleo user USB → Pi; TinyUSB CDC ACM (`cafe:4001`, usually `/dev/ttyACM1`); ops GUI ST-LINK vs CDC port picker; `pi-uart --port`.
