#!/usr/bin/env bash
#From the PC: SSH to the Pi for LAN smoke (#19), bench_watch (#20), or static IPs.
#
#  ./build.sh pi-smoke              # ping+curl on the Pi against .61
#  ./build.sh pi-smoke install      # smoke + install timer
#  ./build.sh pi-static             # copy+run set_static_ips.sh on the Pi (sudo)
#  PI_HOST=pi@192.168.1.60 ./build.sh pi-smoke
#
#Docs: docs/guides/bench_lan.md
#One-time on the PC (password once): ssh-copy-id pi@192.168.1.60
#Scripts live in this repo — they are not on the Pi until copied.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
SRC="$ROOT/scripts/pi"
NUCLEO_IP="${NUCLEO_IP:-192.168.1.61}"
mode=smoke
case "${1:-}" in
	install) mode=install ;;
	static) mode=static ;;
	""|smoke) mode=smoke ;;
	*)
		echo "Usage: $0 [smoke|install|static]" >&2
		exit 2
		;;
esac

ssh_ok() {
	ssh -o BatchMode=yes -o ConnectTimeout=4 -o StrictHostKeyChecking=accept-new \
		"$1" true >/dev/null 2>&1
}

pick_host() {
	if [[ -n "${PI_HOST:-}" ]]; then
		echo "$PI_HOST"
		return
	fi
	local cand
	for cand in \
		pi@rpi.local \
		pi@192.168.1.60 \
		pi@192.168.1.4
	do
		if ssh_ok "$cand"; then
			echo "$cand"
			return
		fi
	done
	return 1
}

host=$(pick_host) || {
	echo "ERROR: no SSH key auth to the Pi (tried pi@rpi.local .60 .4)." >&2
	echo "On this PC (types the Pi password once, installs your public key):" >&2
	echo "  ssh-copy-id pi@192.168.1.60" >&2
	echo "Then: ./build.sh pi-static   # pin eth .60 + wifi .4" >&2
	echo "      ./build.sh pi-smoke install" >&2
	echo "Other user/IP: PI_HOST=user@host ./build.sh pi-smoke" >&2
	if [[ -f "$HOME/.ssh/id_ed25519.pub" ]]; then
		echo "Public key:" >&2
		cat "$HOME/.ssh/id_ed25519.pub" >&2
	fi
	exit 1
}

echo "Pi: $host"

if [[ "$mode" == static ]]; then
	echo "=== pin eth .60 + wifi .4 (sudo on Pi) ==="
	#set_static_ips.sh lives in the firmware repo on the PC — copy it over.
	scp -o BatchMode=yes "$SRC/set_static_ips.sh" "${host}:/tmp/set_static_ips.sh"
	# -t so sudo can prompt for the Pi password if needed
	ssh -t "$host" 'sudo bash /tmp/set_static_ips.sh; rm -f /tmp/set_static_ips.sh'
	echo "Done."
	exit 0
fi

echo "=== #19 smoke (on Pi → Nucleo $NUCLEO_IP) ==="
ssh -o BatchMode=yes "$host" bash -s -- "$NUCLEO_IP" <<'EOF'
set -u
ip="$1"
echo "Pi addrs:"; ip -br addr || true
echo "--- ping ---"
ping -c 3 -W 2 "$ip"
echo "--- curl ---"
curl -fsS --connect-timeout 3 --max-time 5 "http://${ip}/"
echo
echo "SMOKE_OK"
EOF

if [[ "$mode" == install ]]; then
	echo "=== #20 install bench_watch timer ==="
	remote_tmp=$(ssh -o BatchMode=yes "$host" 'mktemp -d /tmp/bench_watch.XXXXXX')
	scp -o BatchMode=yes \
		"$SRC/bench_watch.sh" \
		"$SRC/bench-watch.service" \
		"$SRC/bench-watch.timer" \
		"$SRC/install_bench_watch.sh" \
		"${host}:${remote_tmp}/"
	ssh -o BatchMode=yes "$host" "SRC=$remote_tmp bash $remote_tmp/install_bench_watch.sh; rm -rf $remote_tmp"
fi

echo "Done."
