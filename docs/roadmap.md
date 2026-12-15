# Roadmap

Single plan of next actions (ordered by what you can do first), then detail for pending rows.
Wiring pin map (no plan text): [Bench station](guides/bench_station.md).
Finished checks and kit notes: [Done](#done).

## Plan
**Order rule:** Fri/Sat deliveries → morpho LED bring-up → DS1302 / IMU / M5. (ETH / LAN + Pi watcher done — [Done](#done).)

**Constraints:** soldering iron + multi-row tray arriving **Friday**; morpho berg strips arriving **Saturday**; breadboard + Duponts + Ethernet cables on hand; no perfboard; CN11/CN12 bare until headers soldered. M5StickC + IMU are **3.3 V only** (no Uno 5 V bus).

| # | Action | Status |
|---|--------|--------|
| 6 | Buy DS1302 coin cell | Later |
| 7 | Receive soldering iron | Pending — Friday |
| 8 | Receive multi-row tray | Pending — Friday |
| 9 | Receive morpho berg strips (CN11 + CN12) | Pending — Saturday |
| 10 | Place tray + PC + Nucleo + ST-LINK (+ Pi aside) | Pending — after 8 |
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
| 23 | Wire M5StickC on USART2 (3.3 V) | Pending — after 12 |
| 24 | Firmware: UART link Nucleo ↔ M5 | Pending — after 23 |
| 25 | Stretch: M5 Wi‑Fi ↔ Nucleo/Pi | Pending — after 24 |

Next: Fri/Sat kit → morpho LEDs (#7–15); optional now: breadboard prep (#11), DS1302 coin cell (#6). Stages: [Firmware stages](#firmware-stages).

## Detailed actions (pending)
How to do each open Plan row.

### 6 — DS1302 coin cell
Buy when ready for DS1302 keep-alive. Not a blocker for #13–15.

### 7 — Soldering iron
Replacement arriving **Friday**. Needed before 12.

### 8 — Multi-row tray
Arriving **Friday**. One home for Nucleo, breadboard, Duponts, modules (keep 3.3 V apart from Uno / 5 V).

### 9 — Morpho berg strips
Male pin headers for **both** CN11 and CN12. Arriving **Saturday**.

### 10 — Place bench core
On the tray (8): Nucleo + ST-LINK USB + room for the breadboard; Pi aside.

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
M5 **3.3 V** UART on PD5 TX / PD6 RX (CN9 D53/D52). Common GND; no 5 V on those lines. Pins: [bench_station.md](guides/bench_station.md).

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
| Pi 4B | Bench host / watcher | eth **`.60`** + wifi **`.4`** static; SSH `rpi` / `rpi.local`; `bench_watch` timer OK |
| µSD (Pi) | Pi boot | Lite 64-bit; Imager via `./build.sh imager` |
| USB reader + SD adapter | PC ↔ cards | |

## Firmware stages
1. LEDs — GPIO/`leds` done (HW morpho: plan #13–15; PWM/DMA #16–17)  
2. ETH / ARP+ICMP+HTTP — Done (see [Done](#done))  
3. Pi as bench watcher — Done (see [Done](#done))  
4. DS1302 — plan #18  
5. I2C + IMU — plan #21–22 (Uno I2C/SPI after)  
6. UART + M5 — plan #23–24  
7. Stretch: M5 Wi‑Fi — plan #25  
8. LSE RTC  
9. EXTI (buttons)  
10. DAC  
11. IWDG (already in tree; exercise on bench)  
12. Flash  
13. USB CDC  
14. Cache / MPU  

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
- RTOSes: μC/OS-III, ThreadX, Zephyr, Mynewt ([comparison](https://en.wikipedia.org/wiki/Comparison_of_real-time_operating_systems)).
- Build and debug: RTOS simulator, target DLL, event-driven PC testing, Emacs + GDB, trace support, IDE debugging, named pipe for HAL simulation.
- Firmware: bootloader over UART, USB, SPI and I2C; a serial protocol to the PC; C++.
- PC tools: symbol viewer, parameter viewer, Wireshark plugin, GUI over a named pipe, binary flasher over the bootloader.
- Full lwIP / DHCP / UDP (current stack is ARP + ICMP + tiny TCP/HTTP only).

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
- Part checks: Uno blink; DS1302 + IMU physically OK (3.3 V); M5StickC USB-C + display OK; buttons continuity OK; Saleae LA OK; WR845N Wi‑Fi SSID up; Nucleo load + UART banner + `led`/`tasks` OK.
- On hand: breadboard, Duponts, Ethernet cables; LED series resistors not needed.
- Arriving: iron + multi-row tray Friday; morpho berg strips Saturday.
- Coding standard doc + CI static analysis (cppcheck, MISRA subset) + no RTOS heap alloc after `run_scheduler()` (`rtos_end_init_phase`).
- **Pi 4B flash + SSH:**
  - **Do not** commit `imager_*.AppImage`. AppImage ≥ 2.0 from [raspberrypi.com/software](https://www.raspberrypi.com/software/) — not apt 1.7. Place under `tools/rpi_imager/` or `~/Desktop`, then `./build.sh imager` (see `tools/rpi_imager/README.md`).
  - **Fresh image:** Lite (64-bit) → gear: user/password, **SSH on**, Wi‑Fi = **Kottarathil**. Write → boot.
  - **IPs (both static — do not leave Wi‑Fi on DHCP):**
    | NIC | Path | Address | Metric |
    |-----|------|---------|--------|
    | `eth0` | WR845N LAN | **`192.168.1.60/24`** | 700 |
    | `wlan0` | Kottarathil Wi‑Fi | **`192.168.1.4/24`** | 600 (default route) |
    - SSH / scripts: prefer **`rpi.local`** or **`.60`** (eth). Wi‑Fi `.4` is backup when the cable is out — never chase a DHCP lease (`.7` etc.).
    - **First login from PC** (installs your key; password once):
      ```sh
      ssh-copy-id pi@192.168.1.60
      ```
      `ssh-copy-id` = SSH in with password + append `~/.ssh/id_ed25519.pub` to the Pi’s `authorized_keys`. After that: `ssh pi@192.168.1.60` with no password.
    - **Pin both NICs** (script is in the **PC** firmware tree — push it; do not expect `scripts/pi/` on the Pi):
      ```sh
      ./build.sh pi-static
      # equivalent:
      #   scp scripts/pi/set_static_ips.sh pi@192.168.1.60:/tmp/
      #   ssh -t pi@192.168.1.60 'sudo bash /tmp/set_static_ips.sh'
      ```
      Or the raw `nmcli` below. After re-flash: `ssh-copy-id` again if the SD was wiped; re-run `pi-static`; `ssh-keygen -R 192.168.1.60` if the host key changed.
  - **Raspberry Pi Connect:** backup remote access ([connect.raspberrypi.com](https://connect.raspberrypi.com)).
  - Fallback user: `bootfs` `ssh` + `userconf.txt` (`openssl passwd -6`).
- **Bench LAN + Nucleo ETH (former plan #1–5):**
  - **Topology:** Kottarathil = Wi‑Fi / DHCP / internet (`192.168.1.1`); WR845N = extender (LAN DHCP flaky → use static). PC e.g. `.50` on `Kottarathil_EXT`.
  - **Pi static IPs** (`./build.sh pi-static` / `scripts/pi/set_static_ips.sh`, or by hand):
    ```sh
    # eth0 — bench / rpi.local (higher metric = not the default route)
    sudo nmcli con add type ethernet ifname eth0 con-name eth0-static \
      ipv4.method manual ipv4.addresses 192.168.1.60/24 ipv4.gateway 192.168.1.1 \
      ipv4.dns 192.168.1.1 ipv4.route-metric 700
    sudo nmcli con up eth0-static
    # wlan0 — pin the existing Wi‑Fi profile (name is often the SSID)
    sudo nmcli con modify Kottarathil \
      ipv4.method manual ipv4.addresses 192.168.1.4/24 \
      ipv4.gateway 192.168.1.1 ipv4.dns 192.168.1.1 ipv4.route-metric 600
    sudo nmcli con up Kottarathil
    ```
    On the PC, optional `~/.ssh/config`: `Host rpi` / `HostName 192.168.1.60` / `User pi`.
  - **Link:** Nucleo RJ45 → WR845N LAN (green + orange LEDs).
  - **Firmware:** H7 MAC + LAN8742 RMII; static `192.168.1.61/24`; ARP, ICMP echo, tiny TCP/HTTP on `:80` (`GET /`). Shell / GUI `eth`; GUI **Nucleo LAN** (ping / curl / open browser).
  - **Smoke:** `ping 192.168.1.61` and `curl http://192.168.1.61/` from PC (`.50`). From Pi: `./build.sh pi-smoke` (SSH via `rpi.local` / `.60`).
- **Pi LAN smoke + bench watcher (former plan #19–20):**
  - **SSH:** `ssh-copy-id pi@192.168.1.60` once; PC `Host rpi` → `.60`.
  - **Static IPs:** `./build.sh pi-static` → eth **`.60`**, wifi **`.4`** (`scripts/pi/set_static_ips.sh`).
  - **Smoke:** `./build.sh pi-smoke` — on Pi, ping + curl Nucleo `.61` OK.
  - **Watcher:** `./build.sh pi-smoke install` — user timer `bench-watch.timer` every 5 min → `~/bench_watch.log` (`OK ping=1 http=1`). Linger: `sudo loginctl enable-linger $USER` if the timer should survive logout.
