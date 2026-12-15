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
| Pi host (next) | ST‑LINK USB → OpenOCD + USART3 VCP; **user USB** → STM32 CDC (#33–35); ops GUI — [Roadmap #26–35](../roadmap.md#plan) |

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
