#!/usr/bin/env bash
#Install bench_watch.sh + user systemd timer on this Pi (run on the Pi).
#Copies from the directory that contains this script (or pass SRC=).
set -euo pipefail

SRC="${SRC:-$(cd "$(dirname "$0")" && pwd)}"
BIN="$HOME/bin"
UNIT_DIR="${XDG_CONFIG_HOME:-$HOME/.config}/systemd/user"

mkdir -p "$BIN" "$UNIT_DIR"
install -m 755 "$SRC/bench_watch.sh" "$BIN/bench_watch.sh"
install -m 644 "$SRC/bench-watch.service" "$UNIT_DIR/bench-watch.service"
install -m 644 "$SRC/bench-watch.timer" "$UNIT_DIR/bench-watch.timer"

systemctl --user daemon-reload
systemctl --user enable --now bench-watch.timer
#Linger so the timer keeps running after logout (needs sudo once).
if command -v loginctl >/dev/null 2>&1; then
	if ! loginctl show-user "$USER" -p Linger 2>/dev/null | grep -q 'Linger=yes'; then
		echo "Enable lingering so the timer survives logout:"
		echo "  sudo loginctl enable-linger $USER"
	fi
fi

echo "Installed. First check:"
"$BIN/bench_watch.sh" && echo "smoke OK" || echo "smoke FAIL (Nucleo down?)"
echo "Log: ${BENCH_WATCH_LOG:-$HOME/bench_watch.log}"
systemctl --user list-timers --all | grep -E 'bench-watch|NEXT' || true
