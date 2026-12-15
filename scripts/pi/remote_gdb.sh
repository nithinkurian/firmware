#!/usr/bin/env bash
#From the PC: OpenOCD on the Pi (LAN :3333), GDB locally — roadmap #30.
#
#  ./build.sh pi-openocd              # start OpenOCD on Pi (bind 0.0.0.0:3333)
#  ./build.sh pi-kill-openocd         # stop it
#  ./build.sh pi-sync                 # scp all board ELFs → ~/firmware-bench/images/<id>.elf
#  ./build.sh pi-load h7-rtos         # sync that ELF + openocd program on Pi
#  ./build.sh pi-uart [--port /dev/ttyACM1] …  # Pi UART (default UART_PORT=/dev/ttyACM0 ST-LINK;
#                                              # CDC: --port /dev/ttyACM1 or by-id)
#  ./build.sh pi-debug h7-rtos        # gdb -tui → 192.168.1.60:3333 (loads ELF)
#  STLINK_HOST=pi ./build.sh load|openocd|uart|kill-openocd   # same via build.sh
#
#Docs: docs/guides/bench_lan.md
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
SRC="$ROOT/scripts/pi"
OPENOCD_HOST="${OPENOCD_HOST:-192.168.1.60}"
UART_PORT="${UART_PORT:-/dev/ttyACM0}"
GDB="${ARM_GCC_GDB:-$ROOT/tools/gcc-arm-none-eabi-10.3-2021.10/bin/arm-none-eabi-gdb}"
[[ -x "$GDB" ]] || GDB="$(command -v arm-none-eabi-gdb || true)"
BUILD_DIR="${BUILD_DIR:-$ROOT/build/scons}"

mode="${1:-}"
shift || true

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
	for cand in pi@rpi.local pi@192.168.1.60 pi@192.168.1.4; do
		ssh_ok "$cand" && { echo "$cand"; return; }
	done
	return 1
}

host=$(pick_host) || {
	echo "ERROR: no SSH to the Pi. ssh-copy-id pi@192.168.1.60" >&2
	exit 1
}

case "$mode" in
	openocd|pi-openocd)
		echo "Pi: $host — starting OpenOCD (bind 0.0.0.0:3333)"
		scp -o BatchMode=yes "$SRC/openocd_bench.sh" "${host}:/tmp/openocd_bench.sh"
		ssh -o BatchMode=yes "$host" 'chmod +x /tmp/openocd_bench.sh; killall openocd 2>/dev/null || true; sleep 0.3'
		#Background on Pi; log to /tmp
		ssh -o BatchMode=yes "$host" 'nohup /tmp/openocd_bench.sh >/tmp/openocd_bench.log 2>&1 & echo $!'
		for i in $(seq 1 40); do
			if timeout 0.3 bash -c "echo >/dev/tcp/${OPENOCD_HOST}/3333" 2>/dev/null; then
				echo "GDB port open: ${OPENOCD_HOST}:3333"
				echo "Log on Pi: /tmp/openocd_bench.log"
				echo "Next: ./build.sh pi-debug h7-rtos"
				exit 0
			fi
			sleep 0.25
		done
		echo "ERROR: ${OPENOCD_HOST}:3333 not reachable. On Pi: tail /tmp/openocd_bench.log" >&2
		ssh -o BatchMode=yes "$host" 'tail -30 /tmp/openocd_bench.log' >&2 || true
		exit 1
		;;
	kill|kill-openocd|pi-kill-openocd)
		echo "Pi: $host — killall openocd"
		ssh -o BatchMode=yes "$host" 'killall openocd 2>/dev/null && echo stopped || echo none'
		;;
	sync|pi-sync)
		#Copy every board firmware.elf to ~/firmware-bench/images/<target>.elf on the Pi.
		ssh -o BatchMode=yes "$host" 'mkdir -p ~/firmware-bench/images'
		n=0
		shopt -s nullglob
		for elf in "$BUILD_DIR"/h7-*/firmware.elf; do
			id="$(basename "$(dirname "$elf")")"
			echo "sync $id → images/${id}.elf"
			scp -o BatchMode=yes "$elf" "${host}:firmware-bench/images/${id}.elf"
			n=$((n + 1))
		done
		[[ "$n" -gt 0 ]] || { echo "ERROR: no board ELFs under $BUILD_DIR/h7-*/ — build first" >&2; exit 1; }
		echo "Pi: $host — synced $n image(s)"
		;;
	load|pi-load)
		build_id="${1:-}"
		[[ -n "$build_id" ]] || { echo "Usage: $0 load <build_id>" >&2; exit 2; }
		elf="${BUILD_DIR}/${build_id}/firmware.elf"
		[[ -f "$elf" ]] || { echo "ERROR: missing $elf — ./build.sh $build_id" >&2; exit 1; }
		remote="firmware-bench/images/${build_id}.elf"
		echo "Pi: $host — load $elf → $remote"
		ssh -o BatchMode=yes "$host" 'mkdir -p ~/firmware-bench/images; killall openocd 2>/dev/null || true'
		scp -o BatchMode=yes "$elf" "${host}:${remote}"
		#Keep legacy path as a copy of the last load for old scripts.
		ssh -o BatchMode=yes "$host" "cp \$HOME/${remote} \$HOME/firmware-bench/firmware.elf"
		ssh -o BatchMode=yes "$host" \
			"openocd -f board/st_nucleo_h743zi.cfg -c \"program \$HOME/${remote} verify reset exit\""
		;;
	uart|pi-uart)
		#Run uart.py on the Pi (ST-LINK VCP or MCU CDC). Extra args passed through.
		#If the caller already has --port, do not inject UART_PORT (avoids a double --port).
		ssh -o BatchMode=yes "$host" 'mkdir -p ~/firmware-bench'
		scp -o BatchMode=yes "$ROOT/scripts/uart.py" "${host}:firmware-bench/uart.py"
		has_port=0
		for a in "$@"; do
			case "$a" in
				--port|--port=*) has_port=1; break ;;
			esac
		done
		# -tt so the GUI PTY can send stdin to the board.
		if [[ "$has_port" -eq 1 ]]; then
			echo "Pi: $host — uart.py $*"
			exec ssh -tt -o BatchMode=yes "$host" \
				"python3 \$HOME/firmware-bench/uart.py $(printf '%q ' "$@")"
		else
			echo "Pi: $host — uart.py $UART_PORT $*"
			exec ssh -tt -o BatchMode=yes "$host" \
				"python3 \$HOME/firmware-bench/uart.py --port $(printf '%q' "$UART_PORT") $(printf '%q ' "$@")"
		fi
		;;
	debug|pi-debug)
		build_id="${1:-}"
		[[ -n "$build_id" ]] || { echo "Usage: $0 debug <build_id>" >&2; exit 2; }
		elf="${BUILD_DIR}/${build_id}/firmware.elf"
		[[ -f "$elf" ]] || { echo "ERROR: missing $elf — ./build.sh $build_id" >&2; exit 1; }
		[[ -n "$GDB" ]] || { echo "ERROR: arm-none-eabi-gdb not found" >&2; exit 1; }
		if ! timeout 0.3 bash -c "echo >/dev/tcp/${OPENOCD_HOST}/3333" 2>/dev/null; then
			echo "No GDB server at ${OPENOCD_HOST}:3333 — starting pi-openocd…"
			"$0" openocd
		fi
		gdbinit=$(mktemp)
		cat >"$gdbinit" <<EOF
target extended-remote ${OPENOCD_HOST}:3333
monitor reset init
load
monitor reset halt
monitor resume
EOF
		echo "GDB → ${OPENOCD_HOST}:3333  ELF=$elf"
		# -tui if stdout is a tty
		if [[ -t 1 ]]; then
			"$GDB" -q -tui -x "$gdbinit" "$elf"
		else
			"$GDB" -q -x "$gdbinit" -ex "info registers" -ex "monitor halt" -ex "bt" -ex detach -ex quit "$elf"
		fi
		rm -f "$gdbinit"
		;;
	*)
		echo "Usage: $0 openocd|kill-openocd|sync|load <id>|uart [args]|debug <id>" >&2
		exit 2
		;;
esac
