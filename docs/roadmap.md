# Roadmap

Single plan of next actions (ordered by what you can do first), then detail for pending rows.
Wiring pin map (no plan text): [Bench station](guides/bench_station.md).
Finished checks and kit notes: [Done](#done).

## Plan
**Order rule:** do-now **ETH / LAN** first (no morpho needed); then Fri/Sat deliveries; then morpho LED bring-up; then remaining firmware.

**Constraints:** soldering iron + multi-row tray arriving **Friday**; morpho berg strips arriving **Saturday**; breadboard + Duponts + Ethernet cables on hand; no perfboard; CN11/CN12 bare until headers soldered. Nucleo **RJ45 is on-board** — ETH does not wait on morpho.

| # | Action | Status |
|---|--------|--------|
| 1 | Bench LAN (WR845N + Pi) | Done enough — Pi Wi‑Fi `.4` + ETH static `.60` |
| 2 | Nucleo ETH cable + link (WR845N / switch) | Done — RJ45 link LEDs up (green + orange, occasional blink) |
| 3 | Firmware: ETH / ARP+ICMP (static `192.168.1.61`) | Done — flash & `ping` (plan #4) |
| 4 | Host ↔ Nucleo IP smoke (`ping`) | Done enough — `ping 192.168.1.61` OK from PC (`.50`); confirm from Pi when SSH handy |
| 5 | Stretch: HTTP on Nucleo | Done — `http://192.168.1.61/` (GET /) |
| 6 | Buy DS1302 coin cell | Later |
| 7 | Receive soldering iron | Pending — Friday |
| 8 | Receive multi-row tray | Pending — Friday |
| 9 | Receive morpho berg strips (CN11 + CN12) | Pending — Saturday |
| 10 | Place tray + PC + Nucleo + ST-LINK | Pending — after 8 |
| 11 | Set up breadboard for LEDs | Pending — after 10 (or prep now) |
| 12 | Solder morpho headers on CN11/CN12 | Pending — after 7 + 9 |
| 13 | Wire one LED on bit 0 | Pending — after 12 |
| 14 | Run `leds 0x1` | Pending — after 13 |
| 15 | Run `leds sweep` | Pending — after 14 (full bank wired) |
| 16 | Firmware: LED PWM | Pending — after 15 |
| 17 | Firmware: LED BSRR DMA | Pending — after 16 |
| 18 | Firmware: DS1302 | Pending — after 12 |

ETH (#1–5) done. Next: Fri/Sat kit → morpho LEDs. Stages: [Firmware stages](#firmware-stages).

## Detailed actions (pending)
How to do each open Plan row.

### 1 — Bench LAN — Done enough
**Topology (Kottarathil modem is far — no cable to it)**
- **Kottarathil** = main Wi‑Fi / DHCP / internet (`192.168.1.1`).
- **WR845N** = **extender** near the bench (bridges onto `192.168.1.0/24`). LAN-port **DHCP often fails**; **static IPv4 works**.

**How Pi addresses are assigned**
| Address | Interface | How it got there |
|---------|-----------|------------------|
| `192.168.1.4` | `wlan0` | **DHCP** from Kottarathil (may change after re-lease). Identify: `ip -br addr show wlan0` or router client list. SSH: `ssh pi@192.168.1.4` |
| `192.168.1.60` | `eth0` | **Static** (manual) via WR845N Ethernet — not DHCP. SSH: `ssh pi@192.168.1.60` |

**Raspberry Pi Connect** (browser remote shell/desktop when LAN IP is unknown or SSH drops after Wi‑Fi changes): enable on the Pi (`raspi-config` or `rpi-connect on` after install), sign in at [connect.raspberrypi.com](https://connect.raspberrypi.com). Useful backup to local SSH; needs Pi internet (Kottarathil). Can also show the Pi’s current IP from the Connect UI.

Set / restore Ethernet static on the Pi:
```sh
sudo nmcli con add type ethernet ifname eth0 con-name eth0-static \
  ipv4.method manual ipv4.addresses 192.168.1.60/24 ipv4.gateway 192.168.1.1 \
  ipv4.dns 192.168.1.1 ipv4.route-metric 700
sudo nmcli con up eth0-static
# if connection already exists: sudo nmcli con up eth0-static
ip -br addr show eth0
```
(`metric 700` keeps default route on Wi‑Fi; Ethernet still reachable at `.60`.)

PC on `Kottarathil_EXT`: DHCP may fail — static e.g. `192.168.1.50/24` gateway `.1` works. `_EXT` SSID may not always appear to the Pi; main **Kottarathil** SSID is enough for Pi Wi‑Fi.

### 2 — Nucleo ETH cable + link — Done
- Ethernet: Nucleo **RJ45** → WR845N **LAN**. Link LEDs: green + orange, occasional orange blink.
- Reserved address for firmware: **`192.168.1.61/24`**, gateway `192.168.1.1` (same LAN as Pi `.60` / `.4`).

### 3 — Firmware: ETH / ARP+ICMP — Done
- H7 MAC + LAN8742 RMII; static IP `192.168.1.61/24`; tiny ARP + ICMP echo (not full lwIP yet).
- Shell `eth`: link, IP, MAC, RX/TX counts. Task `eth` polls RX.
- Pins: on-board RJ45 only — [bench_station.md](guides/bench_station.md).

### 4 — Host ↔ Nucleo IP smoke — Done enough
- From PC (`.50`): `ping 192.168.1.61` — OK (ARP + ICMP echo).
- From Pi (`.60` / `.4`): same when SSH available.
- Nucleo outbound ping not required yet (no full stack).

### 5 — Stretch: HTTP on Nucleo — Done
- Tiny TCP listener on port 80; `GET /` returns a short plain-text page (not full lwIP).
- Smoke: `curl http://192.168.1.61/` or open that URL in a browser; shell `eth` shows `http=` hit count.

### 6 — DS1302 coin cell
Buy when ready for DS1302 keep-alive. Not a blocker for ETH or #13–15.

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

## Inventory
| Part | Role | Status |
|------|------|--------|
| Nucleo-H743ZI | Hub | Load/UART/`led`/`tasks` OK; morpho headers pending |
| DS1302 | 3-wire RTC | Physically OK; **3.3 V only** |
| 16 LEDs (no series R needed) | `leds` | FW done; HW pending |
| Breadboard + Duponts | Wiring | On hand |
| Ethernet cables | LAN | On hand |
| Arduino Uno | Fake I2C/SPI | Blink OK |
| Level shifter | 3.3 ↔ 5 V | |
| M5StickC Plus2 | UART / Wi-Fi | USB-C OK; display on; **3.3 V** UART later |
| MPU/ITG IMU | I²C | Physically OK; **3.3 V only** |
| Push buttons | EXTI | Continuity OK |
| USB-UART | Second link | |
| Logic analyzer | Capture | Saleae / fx2lafw OK (`./build.sh analyzer`, `sigrok-cli --scan`) |
| WR845N | Bench extender | Extends Kottarathil; LAN DHCP flaky, static OK |
| Pi 4B | 2nd host | SSH OK: Wi‑Fi `.4` (DHCP) + ETH `.60` (static) |
| µSD (Pi) | Pi boot | Lite 64-bit; Imager 2.0 AppImage (gear user/SSH) |
| USB reader + SD adapter | PC ↔ cards | |

## Firmware stages
1. LEDs — GPIO/`leds` done (HW morpho later: plan #13–15; PWM/DMA plan #16–17)  
2. **ETH / ARP+ICMP+HTTP** (plan #3–5) — Done; ping + `http://192.168.1.61/`  
3. **Pi ↔ Nucleo on LAN** (plan #4) — Done enough from PC; confirm from Pi when handy  
4. DS1302 (plan #18)  
5. LSE RTC  
6. I2C (Uno / IMU)  
7. SPI  
8. EXTI  
9. DAC  
10. UART / M5  
11. IWDG (already in tree; exercise on bench)  
12. Flash  
13. USB CDC  
14. Cache / MPU  
15. Stretch: M5 Wi-Fi  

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
- **Pi 4B flash + SSH (current recipe):**
  - **Do not** commit `imager_*.AppImage`. AppImage ≥ 2.0 from [raspberrypi.com/software](https://www.raspberrypi.com/software/) — not apt 1.7. Place under `tools/rpi_imager/` or `~/Desktop`, then `./build.sh imager` (see `tools/rpi_imager/README.md`).
  - **Fresh image:** Lite (64-bit) → gear: user/password, **SSH on**, Wi‑Fi = **Kottarathil**. Write → boot.
  - **IPs:** `wlan0` **DHCP** (example `192.168.1.4` — check with `ip -br addr`); `eth0` via WR845N = **static** `192.168.1.60/24` (`nmcli` eth0-static above). After re-flash: `ssh-keygen -R <ip>`.
  - **Raspberry Pi Connect:** backup remote access + find IP when SSH/`pi.local` fail ([connect.raspberrypi.com](https://connect.raspberrypi.com); needs internet on the Pi).
  - Nucleo ETH next (plan #2–4): static `192.168.1.61` via WR845N. Fallback user: `bootfs` `ssh` + `userconf.txt` (`openssl passwd -6`).
