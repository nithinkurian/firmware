# Roadmap

Single plan of next actions, then detail for what is still pending.
Wiring pin map (no plan text): [Bench station](guides/bench_station.md).

## Plan
**Constraints:** soldering iron not working; no perfboard (use breadboard); no dedicated tray yet; Nucleo CN11/CN12 bare holes until headers are soldered.

| # | Action | Status |
|---|--------|--------|
| 1 | Label µSD: 16 GB → BBB | Done |
| 2 | Label µSD: 32 GB → Pi | Done |
| 3 | Check Arduino Uno (USB blink) | Pending |
| 4 | Check LCD keypad shield (intact) | Pending |
| 5 | Check DS1302 module (intact, 3.3 V) | Pending |
| 6 | Check IMU (intact, 3.3 V) | Pending |
| 7 | Check M5StickC Plus2 (intact, 3.3 V) | Pending |
| 8 | Check push buttons (continuity) | Pending |
| 9 | Check logic analyzer on PC | Pending |
| 10 | Check WR845N (power + DHCP) | Pending |
| 11 | Load Nucleo over ST-LINK | Pending |
| 12 | Confirm Nucleo boot banner on UART | Pending |
| 13 | Run on-board `led` / `tasks` | Pending |
| 14 | Fix or replace soldering iron | Pending |
| 15 | Buy morpho male headers (CN11 + CN12) | Pending |
| 16 | Buy solderless breadboard | Pending |
| 17 | Buy Dupont jumper wires | Pending |
| 18 | Buy LED series resistors ×16 | Pending |
| 19 | Buy tray / mat for the bench | Pending |
| 20 | Place tray + PC + Nucleo + ST-LINK | Pending |
| 21 | Set up breadboard for LEDs | Pending |
| 22 | Solder morpho headers on CN11/CN12 | Pending |
| 23 | Wire one LED on bit 0 | Pending |
| 24 | Run `leds 0x1` | Pending |
| 25 | Run `leds sweep` | Pending |
| 26 | Flash BeagleBone Black on 16 GB µSD | Pending |
| 27 | Flash Raspberry Pi 4B on 32 GB µSD | Pending |
| 28 | Join WR845N LAN when useful | Pending |
| 29 | Buy DS1302 coin cell | Later |
| 30 | Buy Ethernet cables | Later |
| 31 | Firmware stage 1: LED PWM | Pending (after 25) |
| 32 | Firmware stage 1: LED BSRR DMA | Pending (after 31) |
| 33 | Firmware stage 2: DS1302 | Pending |
| 34 | Add coding standard doc | Pending |
| 35 | Add cppcheck to CI | Pending |
| 36 | Add MISRA checks to CI | Pending |
| 37 | Enforce no allocation after init | Pending |

Skip buying more SBCs until 26 or 27 succeeds. Stages 3–16: [Firmware stages](#firmware-stages).

## Detailed actions (pending)
How to do each open Plan row. Skip Done rows.

### 3 — Arduino Uno blink
Power over USB; load a blink sketch; confirm the on-board LED toggles.

### 4 — LCD keypad shield
Visually intact; connectors not bent; leave unstacked on the Nucleo until stage 4.

### 5 — DS1302
Module present; mark **3.3 V only**; no power test until morpho wiring (stage 2).

### 6 — IMU
Module present; mark **3.3 V only**; no bus test until I²C stage.

### 7 — M5StickC Plus2
Powers on; mark **3.3 V UART** to Nucleo later (stage 9).

### 8 — Push buttons
Continuity across contacts; keep for EXTI stage.

### 9 — Logic analyzer
Plug into PC; device shows up (or `sigrok-cli` sees it).

### 10 — WR845N
Apply power; confirm DHCP assigns an address to a client.

### 11 — Load Nucleo
`./build.sh` then flash `h7-rtos` or `h7-free` over OpenOCD/ST-LINK (no morpho needed).

### 12 — Boot banner on UART
`./build.sh uart`; confirm the boot line (clock, `LOG_OUT`, DMA note).

### 13 — On-board `led` / `tasks`
From the shell: `led` and `tasks` work on LD1–LD3 / task table (still no CN11).

### 14 — Soldering iron
Repair or replace; needed before 22.

### 15 — Morpho headers
Male pin headers for **both** CN11 and CN12 (bare holes today).

### 16 — Solderless breadboard
One full-size (or large half) breadboard for the 16 LED + resistor bank and later sensors.

### 17 — Dupont jumper wires
Male–female (and a few male–male) Duponts to go Morpho header ↔ breadboard.

### 18 — LED series resistors ×16
**220–470 Ω**, through-hole, one per LED (~5 mA from a 3.3 V GPIO).

### 19 — Tray / mat for the bench
You have **no dedicated bench base** yet: boards sit loose on the desk and slide, short, or get knocked when cables move.

**Buy one of:**
- **ESD soldering mat** (rubber, ~30×40 cm or larger) — cheap; stops sliding; some have pockets or magnetic strips for screws/headers; or
- **Shallow plastic project tray / sorting tray** with a flat floor — keeps Nucleo, breadboard, Duponts, and spare modules in one movable “station”; or
- **Anti-slip drawer liner** cut to desk size — minimal option if you already have a clear desk area.

**Not required:** a full lab bench, pegboard, or enclosure. Goal is one defined footprint so step 20 (place PC side + Nucleo + ST-LINK) has a home, and 3.3 V parts are not mixed into a pile with the Uno/5 V shield.

### 20 — Place bench core
On the tray/mat (19): Nucleo + ST-LINK USB + room for the breadboard; LCD stays off the stack; BBB/Pi aside.

### 21 — Breadboard for LEDs
One rail GND; space for 16 LED + resistor pairs per [pin map](guides/bench_station.md) (wire after 22).

### 22 — Solder morpho headers
Iron working (14); headers (15); solder CN11 and CN12.

### 23 — First LED on bit 0
PE1 / CN11 pin 61 → resistor → LED → GND ([pin map](guides/bench_station.md)).

### 24 — `leds 0x1`
Shell or GUI: only bit 0 lit.

### 25 — `leds sweep`
Shell or GUI: each of 16 LEDs in turn (wire the rest of the bank first).

### 26 — BBB on 16 GB
Write a BeagleBone image to the **16 GB** card; boot BBB from it.

### 27 — Pi on 32 GB
Write a Raspberry Pi OS image to the **32 GB** card; boot Pi 4B from it.

### 28 — WR845N LAN
After 10 (and when useful): put BBB/Pi/PC on the same WR845N network.

### 29–30 — Later buys
Coin cell for DS1302; Ethernet cables for LAN bring-up. Not blockers for 1–25.

### 31 — LED PWM
After GPIO bank works: timer PWM on the LED pins (or a subset). Pins: [bench_station.md](guides/bench_station.md).

### 32 — LED BSRR DMA
After PWM: DMA-driven GPIO BSRR updates for the bank.

### 33 — DS1302
Bit-bang CLK/DAT/RST on PD3/PD4/PD7; read/set time. Pins: [bench_station.md](guides/bench_station.md).

### 34 — Coding standard
Short project coding-standard doc (DO-178C-style practices; no requirement IDs yet).

### 35 — cppcheck in CI
Run cppcheck in GitHub Actions; fail the job on findings you care about.

### 36 — MISRA in CI
MISRA (or subset) checks in CI alongside or after cppcheck.

### 37 — No allocation after init
Policy + review/CI guard: heap alloc only before scheduler start / app init complete.

## Inventory
| Part | Role | Status |
|------|------|--------|
| Nucleo-H743ZI | Hub | Morpho headers pending |
| DS1302 | 3-wire RTC | Untested |
| 16 LEDs + resistors | `leds` | FW done; HW pending |
| 1602 LCD shield | UI + A0 | Untested |
| Arduino Uno | Fake I2C/SPI | Check blink |
| Level shifter | 3.3 ↔ 5 V | |
| M5StickC Plus2 | UART / Wi-Fi | 3.3 V |
| MPU/ITG IMU | I²C | 3.3 V |
| Push buttons | EXTI | Continuity |
| USB-UART | Second link | |
| Logic analyzer | Capture | |
| WR845N | LAN | |
| BeagleBone Black | 2nd host | **µSD 16 GB** |
| Pi 4B | 2nd host | **µSD 32 GB** |
| µSD 16 GB | BBB boot | OK (PC write test) |
| µSD 32 GB | Pi boot | OK (PC write test) |
| USB reader + SD adapter | PC ↔ cards | |

## Firmware stages
1. LEDs — GPIO/`leds` done → PWM (31) → BSRR DMA (32)  
2. DS1302 (33)  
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
- µSD PC write test: 16 GB (BBB) and 32 GB (Pi) FAT32 OK; cards labeled.
