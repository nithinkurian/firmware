#!/usr/bin/env bash
#Run on the Pi (or via: ./build.sh pi-openocd). OpenOCD for Nucleo with GDB on all
#interfaces so the PC can: target extended-remote 192.168.1.60:3333
#Docs: docs/guides/bench_lan.md ; roadmap #30
set -euo pipefail

BIND="${OPENOCD_BIND:-0.0.0.0}"
CFG="${OPENOCD_CFG:-board/st_nucleo_h743zi.cfg}"

command -v openocd >/dev/null || { echo "openocd not found (sudo apt install openocd)" >&2; exit 1; }
if ss -ltn 2>/dev/null | grep -q ':3333 '; then
	echo "OpenOCD already listening on :3333 — stop it first: killall openocd" >&2
	exit 1
fi

echo "OpenOCD: $CFG  bindto $BIND  gdb :3333"
exec openocd -f "$CFG" -c "bindto $BIND" -c init -c "arm semihosting enable"
