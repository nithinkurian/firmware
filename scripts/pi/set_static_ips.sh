#!/usr/bin/env bash
#Run once on the Pi (sudo). Pins both NICs so SSH does not chase DHCP.
#
#  eth0  (WR845N)   → 192.168.1.60/24  metric 700  (bench / rpi.local)
#  wlan0 (Kottarathil) → 192.168.1.4/24   metric 600  (internet default route)
#
#This file lives in the firmware repo on the PC. From the PC after ssh-copy-id:
#  ./build.sh pi-static
#Or: scp scripts/pi/set_static_ips.sh pi@192.168.1.60:/tmp/ && \
#    ssh -t pi@192.168.1.60 'sudo bash /tmp/set_static_ips.sh'
#
#Override: ETH_IP=… WIFI_IP=… WIFI_CON=Kottarathil sudo -E bash set_static_ips.sh
set -euo pipefail

ETH_IP="${ETH_IP:-192.168.1.60/24}"
WIFI_IP="${WIFI_IP:-192.168.1.4/24}"
GW="${GW:-192.168.1.1}"
DNS="${DNS:-192.168.1.1}"
ETH_METRIC="${ETH_METRIC:-700}"
WIFI_METRIC="${WIFI_METRIC:-600}"
ETH_CON="${ETH_CON:-eth0-static}"

if [[ "$(id -u)" -ne 0 ]]; then
	echo "Run with sudo." >&2
	exit 1
fi

#--- eth0: create or update a dedicated static profile ---
if nmcli -t -f NAME con show | grep -qx "$ETH_CON"; then
	nmcli con modify "$ETH_CON" \
		connection.interface-name eth0 \
		ipv4.method manual \
		ipv4.addresses "$ETH_IP" \
		ipv4.gateway "$GW" \
		ipv4.dns "$DNS" \
		ipv4.route-metric "$ETH_METRIC" \
		ipv6.method disabled
else
	nmcli con add type ethernet ifname eth0 con-name "$ETH_CON" \
		ipv4.method manual \
		ipv4.addresses "$ETH_IP" \
		ipv4.gateway "$GW" \
		ipv4.dns "$DNS" \
		ipv4.route-metric "$ETH_METRIC" \
		ipv6.method disabled
fi
nmcli con up "$ETH_CON"

#--- wlan0: modify the active Wi‑Fi connection (or WIFI_CON) ---
if [[ -z "${WIFI_CON:-}" ]]; then
	WIFI_CON=$(nmcli -t -f NAME,TYPE,DEVICE con show --active \
		| awk -F: '$2=="802-11-wireless" && $3=="wlan0" {print $1; exit}')
fi
if [[ -z "${WIFI_CON:-}" ]]; then
	WIFI_CON=$(nmcli -t -f NAME,TYPE con show \
		| awk -F: '$2=="802-11-wireless" {print $1; exit}')
fi
if [[ -z "${WIFI_CON:-}" ]]; then
	echo "No Wi‑Fi connection profile found. Connect to Kottarathil first, then re-run." >&2
	exit 1
fi

nmcli con modify "$WIFI_CON" \
	ipv4.method manual \
	ipv4.addresses "$WIFI_IP" \
	ipv4.gateway "$GW" \
	ipv4.dns "$DNS" \
	ipv4.route-metric "$WIFI_METRIC" \
	ipv6.method disabled
nmcli con up "$WIFI_CON"

echo "--- result ---"
ip -br addr
ip route | head -10
echo "SSH prefer: rpi.local or ${ETH_IP%/*} (eth). Wi‑Fi fixed at ${WIFI_IP%/*}."
