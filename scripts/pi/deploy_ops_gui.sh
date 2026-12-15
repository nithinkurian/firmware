#!/usr/bin/env bash
#From the PC: copy ops GUI to the Pi and start it (roadmap Done — Pi ops GUI).
#
#  ./build.sh pi-ops-gui           # deploy + run (foreground via nohup)
#  ./build.sh pi-ops-gui install   # also enable user systemd service
#  ./build.sh pi-ops-gui stop
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
SRC="$ROOT/scripts/pi/ops_gui"
mode="${1:-start}"

ssh_ok() {
	ssh -o BatchMode=yes -o ConnectTimeout=4 -o StrictHostKeyChecking=accept-new \
		"$1" true >/dev/null 2>&1
}

pick_host() {
	[[ -n "${PI_HOST:-}" ]] && { echo "$PI_HOST"; return; }
	local cand
	for cand in pi@rpi.local pi@192.168.1.60 pi@192.168.1.4; do
		ssh_ok "$cand" && { echo "$cand"; return; }
	done
	return 1
}

host=$(pick_host) || { echo "ERROR: no SSH to Pi" >&2; exit 1; }
echo "Pi: $host"

remote_dir='~/firmware-bench/ops_gui'

case "$mode" in
	stop)
		ssh -o BatchMode=yes "$host" \
			'systemctl --user stop ops-gui.service 2>/dev/null; pkill -f "ops_gui/server.py" 2>/dev/null; echo stopped'
		exit 0
		;;
	start|install)
		;;
	*)
		echo "Usage: $0 [start|install|stop]" >&2
		exit 2
		;;
esac

ssh -o BatchMode=yes "$host" "mkdir -p $remote_dir/static ~/firmware-bench"
#uart.py list_ports() used by ops GUI (ST-LINK vs CDC picker)
scp -o BatchMode=yes \
	"$ROOT/scripts/uart.py" \
	"${host}:firmware-bench/uart.py"
scp -o BatchMode=yes \
	"$SRC/server.py" \
	"$SRC/ops-gui.service" \
	"${host}:${remote_dir}/"
scp -o BatchMode=yes \
	"$SRC/static/index.html" \
	"$SRC/static/app.js" \
	"$SRC/static/style.css" \
	"${host}:${remote_dir}/static/"

ssh -o BatchMode=yes "$host" bash -s <<'EOF'
set -euo pipefail
DIR="$HOME/firmware-bench/ops_gui"
chmod +x "$DIR/server.py"
#deps
python3 -c 'import serial' 2>/dev/null || { echo "need python3-serial"; exit 1; }
#stop old
systemctl --user stop ops-gui.service 2>/dev/null || true
pkill -f "$DIR/server.py" 2>/dev/null || true
sleep 0.3
EOF

if [[ "$mode" == install ]]; then
	ssh -o BatchMode=yes "$host" bash -s <<'EOF'
set -euo pipefail
UNIT_DIR="${XDG_CONFIG_HOME:-$HOME/.config}/systemd/user"
mkdir -p "$UNIT_DIR"
install -m 644 "$HOME/firmware-bench/ops_gui/ops-gui.service" "$UNIT_DIR/ops-gui.service"
systemctl --user daemon-reload
systemctl --user enable --now ops-gui.service
systemctl --user --no-pager status ops-gui.service | head -15
EOF
else
	ssh -o BatchMode=yes "$host" \
		'nohup python3 "$HOME/firmware-bench/ops_gui/server.py" --bind 0.0.0.0 --port 8765 >/tmp/ops_gui.log 2>&1 & echo $!; sleep 0.5; tail -3 /tmp/ops_gui.log'
fi

echo "Open from PC: http://192.168.1.60:8765"
echo "Or tunnel: ssh -L 8765:127.0.0.1:8765 $host  →  http://127.0.0.1:8765"
