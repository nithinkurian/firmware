# Bench LAN (Nucleo + Pi)

One place for IPs, SSH, smoke, and the Pi watcher. Pin map: [Bench station](bench_station.md). Plan: [Roadmap](../roadmap.md#plan).

## Addresses
| Host | Interface | Address | Notes |
|------|-----------|---------|--------|
| Router (Kottarathil) | — | `192.168.1.1` | Wi‑Fi / DHCP / internet |
| PC | Wi‑Fi (`Kottarathil_EXT`) | e.g. `.50` | GUI / build host |
| Pi | `eth0` → WR845N | **`.60`** static (metric 700) | Prefer for SSH; `rpi.local` |
| Pi | `wlan0` → Kottarathil | **`.4`** static (metric 600) | Default route; backup if cable out |
| Nucleo | RJ45 → WR845N | **`.61`** static | ARP, ICMP, HTTP `:80` |

Do **not** leave Pi Wi‑Fi on DHCP (leases wander, e.g. `.7`). Always SSH via **`.60`** or **`rpi.local`**, not a random Wi‑Fi lease.

**Topology:** Nucleo RJ45 → WR845N LAN (link LEDs on). WR845N extends the same `192.168.1.0/24` as Kottarathil; its own LAN DHCP is flaky → static on Pi eth and Nucleo.

## Nucleo ETH
Firmware: H7 MAC + LAN8742 RMII; tiny stack (ARP, ICMP echo, TCP HTTP `GET /` only — not full lwIP).

| Check | Command |
|-------|---------|
| Ping | `ping 192.168.1.61` |
| HTTP | `curl http://192.168.1.61/` |
| Shell | `eth` ([Console](console.md#shell-commands)) |
| GUI (PC today) | **Nucleo LAN** — Ping / HTTP / Open in browser ([GUI](gui.md)) |
| Pi host | ST‑LINK USB → OpenOCD + USART3 VCP; **user USB** → STM32 CDC ACM (`LOG_OUT=cdc`, usually `/dev/ttyACM1`) — [Console](console.md#usb-cdc-console); ops GUI port picker (#35) |

### ST‑LINK on the Pi (permissions)
If OpenOCD prints `LIBUSB_ERROR_ACCESS`, install udev rules (once), then unplug/replug if needed:
```sh
# /etc/udev/rules.d/99-stlink.rules — MODE 0666, GROUP plugdev, products 3748/374b/374f/3752
sudo udevadm control --reload-rules && sudo udevadm trigger
openocd -f board/st_nucleo_h743zi.cfg -c "init; exit"
```
VCP: `/dev/ttyACM0` (user in `dialout` / `plugdev`). Also: `sudo apt install openocd python3-serial`.

**Load from PC (build on PC, flash on Pi):**
```sh
./build.sh h7-rtos
scp build/scons/h7-rtos/firmware.elf pi@192.168.1.60:~/firmware-bench/
ssh pi@192.168.1.60 'openocd -f board/st_nucleo_h743zi.cfg -c "program ~/firmware-bench/firmware.elf verify reset exit"'
```

**UART on Pi** (match `BAUD` in `build_info.txt`, default 115200):
```sh
ssh pi@192.168.1.60
# after reset, use scripts/uart.py or: python3 -m serial.tools.miniterm /dev/ttyACM0 115200
```
**User USB CDC** (`LOG_OUT=cdc`): second ACM next to ST-LINK — [Console](console.md#usb-cdc-console).
```sh
ssh pi@192.168.1.60 'lsusb; ls -l /dev/ttyACM*'   # cafe:4001 → ttyACM1 typically
./build.sh pi-uart --port /dev/ttyACM1
# or ops GUI → Logs → pick "MCU CDC" → UART
./build.sh pi-ops-gui
```

**Remote GDB (#30)** — OpenOCD on Pi, GDB on PC (ST‑LINK cable stays on Pi):
```sh
./build.sh pi-openocd              # listens on 192.168.1.60:3333
./build.sh pi-debug h7-rtos        # gdb -tui on PC; Ctrl-C to halt
./build.sh pi-kill-openocd
```

**Ops GUI (#31)** — Pi web UI styled like the PC GUI (sidebar + tabs + ANSI + UART shell/task table):
```sh
./build.sh pi-ops-gui install      # http://192.168.1.60:8765
./build.sh pi-ops-gui stop
```

**PC GUI with ST-LINK on the Pi:** set **ST-LINK → Pi**. OpenOCD / Load / UART / Dump board go to the Pi. **Sync images → Pi** copies every built `h7-*` ELF to `~/firmware-bench/images/<target>.elf`. **Update Pi ops** redeploys the Pi page. Semi/SWO need the cable on this PC (those buttons hide when host is Pi).

| Pi ops GUI | PC GUI only |
|------------|-------------|
| OpenOCD / Kill / Load (pick image) | Build / Clean / options |
| UART (ST-LINK / CDC port picker + baud) | Semihosting, SWO (ST-LINK on PC); CDC via `--port` extra args when host=Pi |
| Nucleo LAN | Decode, analyzer, Run on PC |
| Watch log | Coverage reports; Dump board with ST-LINK=Pi |

```sh
./build.sh pi-sync              # all board ELFs → Pi images/
./build.sh pi-load h7-rtos      # sync one + flash
```
## Pi: first setup
Scripts live in the **PC** firmware tree (`scripts/pi/`). They are not on the Pi until copied (`./build.sh pi-*`).

1. **Image** (once): Lite 64-bit via `./build.sh imager` ([rpi_imager README](../../tools/rpi_imager/README.md)). Gear: user/password, SSH on, Wi‑Fi = Kottarathil. Do not commit the AppImage.
2. **SSH key** (once, on the PC — password once):
   ```sh
   ssh-copy-id pi@192.168.1.60
   # installs ~/.ssh/id_ed25519.pub → Pi authorized_keys
   ssh pi@192.168.1.60          # or: ssh rpi
   ```
   Optional `~/.ssh/config`: `Host rpi` / `HostName 192.168.1.60` / `User pi`.
3. **Static IPs** (from PC):
   ```sh
   ./build.sh pi-static         # scp + sudo set_static_ips.sh → eth .60, wifi .4
   ```
4. **Smoke + watcher** (from PC):
   ```sh
   ./build.sh pi-smoke          # on Pi: ping + curl Nucleo .61
   ./build.sh pi-smoke install  # + 5 min timer → ~/bench_watch.log
   ```
   Override host: `PI_HOST=pi@192.168.1.60 ./build.sh pi-smoke`.

**Watcher:** user systemd `bench-watch.timer` every 5 minutes appends `OK`/`FAIL` to `~/bench_watch.log` on the Pi only (no GUI). Survive logout: `sudo loginctl enable-linger $USER` on the Pi.

**After re-flash:** `ssh-copy-id` again; `./build.sh pi-static`; `ssh-keygen -R 192.168.1.60` if the host key changed. Backup remote: [Raspberry Pi Connect](https://connect.raspberrypi.com).

### Raw `nmcli` (same as `pi-static`)
```sh
sudo nmcli con add type ethernet ifname eth0 con-name eth0-static \
  ipv4.method manual ipv4.addresses 192.168.1.60/24 ipv4.gateway 192.168.1.1 \
  ipv4.dns 192.168.1.1 ipv4.route-metric 700
sudo nmcli con up eth0-static
sudo nmcli con modify Kottarathil \
  ipv4.method manual ipv4.addresses 192.168.1.4/24 \
  ipv4.gateway 192.168.1.1 ipv4.dns 192.168.1.1 ipv4.route-metric 600
sudo nmcli con up Kottarathil
```

## What is where
| Want | Use |
|------|-----|
| PC ↔ Nucleo smoke | Terminal or GUI **Nucleo LAN** |
| Pi ↔ Nucleo smoke | `./build.sh pi-smoke` |
| Periodic check while PC sleeps | Pi `~/bench_watch.log` (`pi-smoke install`) |
| Pin map / morpho | [Bench station](bench_station.md) |
| Next hardware steps | [Roadmap Plan](../roadmap.md#plan) |
