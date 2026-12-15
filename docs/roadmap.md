# Roadmap

Single plan of next actions (ordered by what you can do first), then detail for pending rows.
- Pins: [Bench station](guides/bench_station.md)
- LAN / Pi / Nucleo ETH (IPs, SSH, smoke, watcher): [Bench LAN](guides/bench_lan.md)
- Finished work: [Done](#done)

## Plan
**Order rule:** (A) Pi bench-host path can start **now** in parallel with waiting for kit. (B) Fri/Sat → morpho LEDs → DS1302 / IMU / M5. ETH / LAN watcher done — [Done](#done) / [Bench LAN](guides/bench_lan.md).

**Roles (fixed):** **Cursor + build stay on the PC.** Pi is the always-on bench host (ST‑LINK USB, user USB/CDC, UART console, LAN watch, later ops GUI). Do not move Cursor to the Pi.

**Constraints:** soldering iron + multi-row tray arriving **Friday**; morpho berg strips arriving **Saturday**; breadboard + Duponts + Ethernet cables on hand; no perfboard; CN11/CN12 bare until headers soldered. M5StickC + IMU are **3.3 V only** (no Uno 5 V bus). **USART2 = M5 only**. Two different USB plugs on the Nucleo (do not mix them up):
| Nucleo connector | Goes to | What it is |
|---|---|---|
| **ST‑LINK** micro‑USB | Pi (#26) | Debugger SWD + **USART3 VCP** (existing console) — not the STM32 USB peripheral |
| **User USB** micro‑USB (MCU OTG FS) | Pi (#33) | **STM32 USB device** — **CDC ACM for now** (#34–35); DFU/MSC/bulk later |

### A — Pi as bench host (can do before morpho)
| # | Action | Status |
|---|--------|--------|
| 26 | Plug Nucleo ST‑LINK micro‑USB into the **Pi** (not the PC) | Done — `0483:374b`, `/dev/ttyACM0` |
| 27 | On Pi: see VCP (`/dev/ttyACM*` / `ttyUSB*`) + run OpenOCD against the Nucleo | Done — OpenOCD + `ttyACM0`; udev `99-stlink.rules` |
| 28 | From PC: build, `scp` ELF (or sync repo), **load via SSH on Pi** | Done — `openocd … program … verify reset exit` |
| 29 | Pi UART console: `uart.py` / `./build.sh uart` equivalent over SSH; shell `help`/`tasks` | Done — `/dev/ttyACM0` @ 115200; `help`/`tasks` OK |
| 30 | Optional: OpenOCD on Pi, **GDB on PC** → `192.168.1.60:3333` (Cursor debug, cable stays on Pi) | Done — `./build.sh pi-openocd` / `pi-debug` |
| 31 | Ops GUI on Pi: uart + ping/curl `.61` + watch-log tail (LAN bind / SSH tunnel); **not** full build GUI | Done — `./build.sh pi-ops-gui` → http://192.168.1.60:8765 |
| 32 | Stretch: Pi GUI **Load** button (OpenOCD on Pi) | Pending — after 28 + 31 |
| 33 | Second cable: Nucleo **user USB** (MCU) → Pi USB port | Pending — after 26 (HW check now; FW later) |
| 34 | Firmware: USB device + **CDC ACM only** (no DFU yet) | Pending — after 33 (big FW; after LEDs OK is fine) |
| 35 | Pi: second TTY from CDC; ops GUI / shell over CDC as well as ST‑LINK VCP | Pending — after 34 |
| — | DFU / bulk / MSC over user USB | **Later** — not in this plan |

### B — Morpho / modules (after Fri/Sat kit)
| # | Action | Status |
|---|--------|--------|
| 6 | Buy DS1302 coin cell | Later |
| 7 | Receive soldering iron | Pending — Friday |
| 8 | Receive multi-row tray | Pending — Friday |
| 9 | Receive morpho berg strips (CN11 + CN12) | Pending — Saturday |
| 10 | Place tray + Nucleo + Pi; ST‑LINK USB → **Pi** (#26) | Pending — after 8 |
| 11 | Set up breadboard for LEDs | Pending — after 10 (or prep now) |
| 12 | Solder morpho headers on CN11/CN12 | Pending — after 7 + 9 |
| 13 | Wire one LED on bit 0 | Pending — after 12 |
| 14 | Run `leds 0x1` | Pending — after 13 |
| 15 | Run `leds sweep` | Pending — after 14 (full bank wired) |
| 16 | Firmware: LED PWM | Pending — after 15 |
| 17 | Firmware: LED BSRR DMA | Pending — after 16 |
| 18 | Firmware: DS1302 | Pending — after 12 |
| 21 | Wire IMU on I2C1 (3.3 V) | Pending — after 12 |
| 22 | Firmware: I2C + IMU read | Pending — after 21 |
| 23 | Wire M5StickC on **USART2** (3.3 V) | Pending — after 12 |
| 24 | Firmware: UART link Nucleo ↔ M5 | Pending — after 23 |
| 25 | Stretch: M5 Wi‑Fi ↔ Nucleo/Pi | Pending — after 24 |

**Next:** **#32** stretch Load in ops GUI, or **#33** plug user USB; Fri/Sat kit → morpho **#7–15**. CDC FW **#34** after LEDs OK. Stages: [Firmware stages](#firmware-stages).

## Detailed actions (pending)
How to do each open Plan row.

### 26 — ST‑LINK USB on the Pi
Move the Nucleo’s ST‑LINK micro‑USB from the PC to a Pi USB port. One cable = SWD + USART3 VCP. PC keeps Cursor; use SSH / browser to the Pi. [Bench LAN](guides/bench_lan.md) IPs unchanged (ETH still `.61`).

### 27 — OpenOCD + VCP on the Pi
Install/use OpenOCD on the Pi (or a synced `tools/` tree). Confirm `ls /dev/ttyACM*` (VCP). `openocd` with the Nucleo H743 cfg until it attaches. udev rules if permission denied.

### 28 — Load from PC via Pi
On PC: `./build.sh h7-rtos` (or GUI build). Copy `firmware.elf` to the Pi (or `git pull` there). SSH: run the same load/OpenOCD flow the PC uses today. Goal: PC off or undocked, bench still flashable.

### 29 — UART console on the Pi
Point `scripts/uart.py` at the Pi’s VCP (run on Pi, or SSH with the device). Check boot banner + shell. Leaves **USART2** free for M5 (#23).

### 30 — Remote GDB (optional)
```sh
./build.sh pi-openocd          # Pi: OpenOCD bind 0.0.0.0:3333
./build.sh pi-debug h7-rtos    # PC: arm-none-eabi-gdb -tui → .60:3333 (load + run)
./build.sh pi-kill-openocd
```
Override: `OPENOCD_HOST=192.168.1.60 PI_HOST=pi@192.168.1.60`. Scripts: `scripts/pi/remote_gdb.sh`, `openocd_bench.sh`. LAN-only — do not expose :3333 to the internet.

### 31 — Ops GUI on the Pi
```sh
./build.sh pi-ops-gui install    # deploy scripts/pi/ops_gui + user systemd service
# browse: http://192.168.1.60:8765
./build.sh pi-ops-gui stop
```
Thin page only: Open UART (`/dev/ttyACM0`), ping/curl Nucleo `.61`, refresh `~/bench_watch.log`. Not build/clean/coverage (those stay on the PC).

### 32 — Pi GUI Load (stretch)
Ops GUI button → OpenOCD load on the Pi (needs #28). Still no Cursor on the Pi.

### 33 — User USB cable (STM32 ↔ Pi)
Second micro‑USB: Nucleo **user USB** connector (STM32 OTG FS — not ST‑LINK) into another Pi USB port. Check UM1974 solder bridges / jumpers so the MCU USB is enabled. Until #34, the Pi may see no useful device (or only power) — that is expected.

### 34 — Firmware: USB CDC (enough for now)
USB device (FS) + **CDC ACM only**. Nucleo enumerates on the Pi as a serial gadget (`/dev/ttyACM*` next to ST‑LINK VCP). Mirror or alternate log/shell. OpenOCD/ST‑LINK load stays the flash path. **DFU deferred** (needs bootloader; current load flow unchanged).

### 35 — Use CDC on the Pi
Two serial devices: ST‑LINK VCP (debug/console) + CDC (MCU USB). Point uart tool / ops GUI at CDC when useful; keep ST‑LINK for OpenOCD/load.

### 6 — DS1302 coin cell
Buy when ready for DS1302 keep-alive. Not a blocker for #13–15.

### 7 — Soldering iron
Replacement arriving **Friday**. Needed before 12.

### 8 — Multi-row tray
Arriving **Friday**. One home for Nucleo, breadboard, Duponts, modules (keep 3.3 V apart from Uno / 5 V).

### 9 — Morpho berg strips
Male pin headers for **both** CN11 and CN12. Arriving **Saturday**.

### 10 — Place bench core
On the tray (8): Nucleo + room for breadboard; **Pi beside**; ST‑LINK USB into the **Pi** (#26), not the PC.

### 11 — Breadboard for LEDs
One rail GND; space for 16 LEDs per [pin map](guides/bench_station.md) (final Morpho wiring after 12).

### 12 — Solder morpho headers
Iron (7) + berg strips (9); solder CN11 and CN12.

### 13 — First LED on bit 0
PE1 / CN11 pin 61 → LED → GND ([pin map](guides/bench_station.md)). No series R (your LEDs).

### 14 — `leds 0x1`
Shell or GUI: only bit 0 lit.

### 15 — `leds sweep`
Shell or GUI: each of 16 LEDs in turn (wire the rest of the bank first).

### 16 — LED PWM
After GPIO bank works: timer PWM on the LED pins (or a subset). Pins: [bench_station.md](guides/bench_station.md).

### 17 — LED BSRR DMA
After PWM: DMA-driven GPIO BSRR updates for the bank.

### 18 — DS1302
Bit-bang CLK/DAT/RST on PD3/PD4/PD7; read/set time. Needs morpho (12). Pins: [bench_station.md](guides/bench_station.md).

### 21 — Wire IMU (I2C1)
MPU/ITG on **I2C1** PB8 SCL / PB9 SDA, **3.3 V** direct (not through the Uno 5 V path). Pins: [bench_station.md](guides/bench_station.md). Needs morpho (12) or Zio headers if already usable for those pins.

### 22 — Firmware: I2C + IMU
Bring up I2C1 HAL; whoami / sample read from the IMU; shell e.g. `imu` for raw or scaled axes. Uno as a second I2C peer (via level shifter) can follow once this works.

### 23 — Wire M5StickC (USART2)
M5 **3.3 V** UART on PD5 TX / PD6 RX (CN9 D53/D52). Common GND; no 5 V on those lines. Pins: [bench_station.md](guides/bench_station.md). Do **not** use USART2 for the Pi — Pi uses ST‑LINK VCP (USART3) via USB (#26–29). Extra morpho UART only if PC and Pi both need a console at once.

### 24 — Firmware: Nucleo ↔ M5 UART
USART2 driver + a tiny line protocol (or raw echo); M5 sketch prints what it gets / sends a button event. Shell e.g. `m5` to send a test line.

### 25 — Stretch: M5 Wi‑Fi
M5 joins Kottarathil; talk to Nucleo `.61` and/or Pi `.60` over Wi‑Fi (HTTP or UDP). Optional after #24; can wait behind LED PWM/DMA if time is short.

## Inventory
| Part | Role | Status |
|------|------|--------|
| Nucleo-H743ZI | Hub | Load/UART/`led`/`tasks` OK; ETH ping + HTTP OK; morpho headers pending |
| DS1302 | 3-wire RTC | Physically OK; **3.3 V only**; plan #18 |
| 16 LEDs (no series R needed) | `leds` | FW done; HW pending (#13–17) |
| Breadboard + Duponts | Wiring | On hand |
| Ethernet cables | LAN | On hand |
| Arduino Uno | Fake I2C/SPI | Blink OK; after IMU (#22) via level shifter |
| Level shifter | 3.3 ↔ 5 V | For Uno only |
| M5StickC Plus2 | UART / Wi-Fi | USB-C + display OK; plan #23–25; **3.3 V** |
| MPU/ITG IMU | I²C | Physically OK; plan #21–22; **3.3 V only** |
| Push buttons | EXTI | Continuity OK; firmware stage later |
| USB-UART | Second link | Optional beside ST-LINK VCP |
| Logic analyzer | Capture | Saleae / fx2lafw OK (`./build.sh analyzer`) |
| WR845N | Bench extender | Done enough (LAN/ETH) |
| Pi 4B | Bench host / watcher | Done — [Bench LAN](guides/bench_lan.md) |
| µSD (Pi) | Pi boot | Lite 64-bit; Imager via `./build.sh imager` |
| USB reader + SD adapter | PC ↔ cards | |

## Firmware stages
1. LEDs — GPIO/`leds` done (HW morpho: plan #13–15; PWM/DMA #16–17)  
2. ETH / ARP+ICMP+HTTP — Done ([Bench LAN](guides/bench_lan.md))  
3. Pi LAN watcher — Done ([Bench LAN](guides/bench_lan.md))  
4. Pi bench host (ST‑LINK USB + UART + ops GUI) — plan #26–32  
5. STM32 user USB → Pi + CDC — plan #33–35  
6. DS1302 — plan #18  
7. I2C + IMU — plan #21–22 (Uno I2C/SPI after)  
8. UART + M5 (USART2) — plan #23–24  
9. Stretch: M5 Wi‑Fi — plan #25  
10. LSE RTC  
11. EXTI (buttons)  
12. DAC  
13. IWDG (already in tree; exercise on bench)  
14. Flash  
15. Cache / MPU  

## Software ideas
Not all are in the Plan table yet. Pi host / ops GUI: plan **#26–32**.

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
- **USB DFU / bulk / MSC** on user USB (after CDC #34–35); DFU needs a bootloader — OpenOCD/ST‑LINK stays the daily flash path.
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
- Drivers: one lifecycle for all (`src/services/driver.c`), used by the console UART (RX ring + shell), semihosting, SWO and the GPIO pins.
- Log output chosen at build time with `LOG_OUT=uart|semi|swo`, one image per target (semihosting and SWO not yet tested on the board).
- Build and tools: SCons, flashing and debugging through OpenOCD and GDB, UART / semi / SWO consoles, fault decoder, web GUI, CI on GitHub Actions.
- Coverage: PC `./build.sh coverage pc`; on-target dump + board report — [Coverage](guides/coverage.md).
- Bench GPIO stage 1 firmware: shell / GUI `leds` (hardware after morpho headers).
- Part checks: Uno blink; DS1302 + IMU physically OK (3.3 V); M5StickC USB-C + display OK; buttons continuity OK; Saleae LA OK; WR845N up; Nucleo load + UART + `led`/`tasks` OK.
- On hand: breadboard, Duponts, Ethernet cables; LED series resistors not needed.
- Arriving: iron + multi-row tray Friday; morpho berg strips Saturday.
- Coding standard + CI static analysis (cppcheck, MISRA subset) + no RTOS heap alloc after `run_scheduler()` (`rtos_end_init_phase`).
- **Bench LAN (former plan #1–5, #19–20):** Nucleo `.61` ping/HTTP OK; Pi eth `.60` + wifi `.4` static; `ssh-copy-id` + `pi-smoke` / `pi-smoke install` (`~/bench_watch.log`). Details: [Bench LAN](guides/bench_lan.md).
