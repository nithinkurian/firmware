#!/usr/bin/env bash

set -euo pipefail
IFS=$'\n\t'

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

# Configuration with sensible defaults; can be overridden via environment
PYTHON="${PYTHON:-python3}"
SCONS="${SCONS:-tools/scons/scons-local-4.9.1/scons.py}"

arguments=()

command_exists() { command -v "$1" >/dev/null 2>&1; }
die() { echo "ERROR: $*" >&2; exit 1; }

usage() {
	cat <<'EOF'
Usage: build.sh [command] [args...]

Commands:
  clean                 - run scons clean
  tree                  - show workspace tree (excludes tools/reference_project)
  treebuild             - show build tree
  openocd               - run openocd with board config (GDB server on localhost:3333)
  kill-openocd          - stop every openocd process (killall)
  load <target_id>      - flash firmware.elf          (needs openocd running)
  debug <target_id>     - flash and debug in gdb -tui (needs openocd running, except pc)
  run <target_id>       - run built ELF on host (pc), no board or openocd
  uart [options]        - serial console (LOG_OUT=uart): log to build/logs/, --expect checks, --decode <target_id>
  semi <target_id> [options] - semihosting console (LOG_OUT=semi): starts openocd, flashes and
                          shows the output like uart (log build/logs/semi_*); stop other openocd first
  swo <target_id> [options]  - SWO console (LOG_OUT=swo): the same through the SWO pin
                          (log build/logs/swo_*); stop other openocd first
  decode <target_id> [log] - decode a fault dump (paste it, or give a log file) to file:line
  analyzer              - run logic analyzer appimage
  imager                - run Raspberry Pi Imager AppImage (tools/rpi_imager/ or ~/Desktop)
  pi-smoke [install]    - SSH to the Pi: ping+curl Nucleo .61 (#19); with install, also deploy the
                          5‑min bench_watch timer (#20). Needs ssh-copy-id once. PI_HOST=user@ip
  pi-static             - copy scripts/pi/set_static_ips.sh to the Pi and run it (eth .60, wifi .4)
  pi-openocd            - start OpenOCD on the Pi (GDB :3333 on LAN). Stop: pi-kill-openocd
  pi-debug <target>     - arm-none-eabi-gdb on PC → Pi OpenOCD (roadmap #30). OPENOCD_HOST=.60
  pi-sync               - scp all board ELFs → Pi ~/firmware-bench/images/<target>.elf
  pi-load <target>      - scp that ELF into images/ + flash via OpenOCD on the Pi
  pi-uart [uart.py args] - UART console on the Pi (/dev/ttyACM0)
  pi-ops-gui [install|stop] - Pi ops GUI (uart / load image / ping / watch) on :8765
  STLINK_HOST=pi|local  - with pi, openocd/kill-openocd/load/uart go to the Pi (PC GUI uses this)
  test [suite...]       - the tests that need no board (default all): lint static uart swo consoles
                          kernel driver smoke gui; see test/run_tests.sh (static needs cppcheck)
  coverage pc|board|dump [target] - gcov: pc report; board report from .gcda; dump via OpenOCD+GDB
                          __gcov_dump on a COVERAGE=1 board image (needs OpenOCD; see docs/guides/coverage.md)
  gui [--port N] [--no-browser] - web page (http://127.0.0.1:8765) with buttons for all of the
                          above, a log view per command (colours, level filter, save); Ctrl-C stops it
  help                  - show this message

  openocd, load, debug, run, uart, semi, swo, decode, analyzer and imager are handled by run.sh.

Targets (listed in SConstruct):
  h7-rtos   STM32H743 Nucleo, custom RTOS
  h7-free   STM32H743 Nucleo, FreeRTOS
  pc        host build with pthreads

Board workflow:
  1. ./build.sh                                  build all targets
  2. Terminal 1: ./build.sh openocd              keep it running, board connected over ST-LINK USB
  3. Terminal 2: ./build.sh load h7-rtos
  Log lines and printf go where LOG_OUT says (one image per target):
    uart (default)  ST-LINK serial port, 115200: ./build.sh uart. load stops openocd when it
                    finishes (monitor exit), so start it again before the next load.
    semi            the openocd terminal; load leaves openocd running (it answers every line).
                    In one terminal: ./build.sh LOG_OUT=semi h7-rtos && ./build.sh semi h7-rtos
    swo             the SWO pin: ./build.sh LOG_OUT=swo h7-rtos && ./build.sh swo h7-rtos

Build options (passed to scons):
  DEMO=<name>           - experiment: none, fault_undef, fault_invstate, fault_div0,
                          fault_div0_task, fpu_tasks, mco2, watchdog (see src/app/demo.c)
  LOG=err|wrn|inf|dbg   - log level (default dbg, which also logs LED changes on the PC; inf for quieter output)
  COLOUR=0              - no ANSI colours in log lines
  OPT=0|g|1|2|s         - optimisation level for everything (default 0)
  CLOCK=pll400|hsi      - board system clock: PLL1 400 MHz (default) or HSI 64 MHz
  LOG_OUT=uart|semi|swo - where log lines and printf go (default uart); on the PC always stdout
  BAUD=<rate>           - console UART baud rate, 9600 .. 4000000 (default 115200, list in SConstruct);
                          above 2000000 (the ST-LINK bridge's known limit) builds with a warning;
                          run.sh uart --decode <target> listens at the rate that target was built with
  UART_DMA=1|0          - console UART sends and receives by DMA (default 1) or with its FIFO interrupts
  COVERAGE=1            - gcov on PC and h7-rtos (not FreeRTOS); shell "coverage" dumps .gcda
                          (board: OpenOCD semihosting); see docs/guides/coverage.md

Environment variables:
  PYTHON, SCONS, ARM_GCC_PATH, ARM_GCC_GDB; SWO_FREQ, SWO_OPENOCD_CMD (swo console, see run.sh)
EOF
}

# Runtime flags with defaults
VERBOSE=${VERBOSE:-0}
DRY_RUN=${DRY_RUN:-0}

# Parse options (short and long) using getopt. Supported options:
# -h|--help, -c|--clean, -v|--verbose, -n|--dry-run, -t|--toolchain <path>, -g|--gdb <path>
if command -v getopt >/dev/null 2>&1; then
	# "+": stop at the first command, so arguments of delegated actions (uart --port ...) pass through
	PARSED=$(getopt -o +hcvnt:g: -l help,clean,verbose,dry-run,toolchain:,gdb: -- "$@") || {
		usage
		exit 2
	}
	eval set -- "$PARSED"
	while true; do
		case "$1" in
			-h|--help)
				usage
				exit 0
				;;
			-c|--clean)
				"$PYTHON" "$SCONS" -Qc
				exit 0
				;;
			-v|--verbose)
				VERBOSE=1; shift
				;;
			-n|--dry-run)
				DRY_RUN=1; shift
				;;
			-t|--toolchain)
				export ARM_GCC_PATH="$2"
				shift 2
				;;
			-g|--gdb)
				export ARM_GCC_GDB="$2"
				shift 2
				;;
			--)
				shift; break
				;;
			*)
				break
				;;
		esac
	done
fi


while [[ $# -gt 0 ]]; do
	case "$1" in
		clean)
			"$PYTHON" "$SCONS" -Qc
			exit 0
			;;
		tree)
			command_exists tree || die "'tree' command not found; install it or run 'ls' instead"
			tree -I tools/ -I reference_project
			exit 0
			;;
		treebuild)
			command_exists tree || die "'tree' command not found; install it or run 'ls' instead"
			tree build -I tools/ -I reference_project -I docs
			exit 0
			;;
		gui)
			shift
			exec "$PYTHON" "${SCRIPT_DIR}/scripts/gui/server.py" "$@"
			;;
		test)
			shift
			exec bash "${SCRIPT_DIR}/test/run_tests.sh" "$@"
			;;
		coverage)
			shift
			if [[ "${1:-}" == dump ]]; then
				shift
				BUILD_DIR="${SCRIPT_DIR}/build/scons" exec bash "${SCRIPT_DIR}/run.sh" coverage-dump "$@"
			fi
			exec bash "${SCRIPT_DIR}/scripts/coverage_report.sh" "$@"
			;;
		pi-smoke)
			shift
			exec bash "${SCRIPT_DIR}/scripts/pi/pi_lan.sh" "$@"
			;;
		pi-static)
			exec bash "${SCRIPT_DIR}/scripts/pi/pi_lan.sh" static
			;;
		pi-openocd)
			exec bash "${SCRIPT_DIR}/scripts/pi/remote_gdb.sh" openocd
			;;
		pi-kill-openocd)
			exec bash "${SCRIPT_DIR}/scripts/pi/remote_gdb.sh" kill-openocd
			;;
		pi-debug)
			shift
			exec bash "${SCRIPT_DIR}/scripts/pi/remote_gdb.sh" debug "$@"
			;;
		pi-sync)
			BUILD_DIR="${SCRIPT_DIR}/build/scons" exec bash "${SCRIPT_DIR}/scripts/pi/remote_gdb.sh" sync
			;;
		pi-load)
			shift
			BUILD_DIR="${SCRIPT_DIR}/build/scons" exec bash "${SCRIPT_DIR}/scripts/pi/remote_gdb.sh" load "$@"
			;;
		pi-uart)
			shift
			exec bash "${SCRIPT_DIR}/scripts/pi/remote_gdb.sh" uart "$@"
			;;
		pi-ops-gui)
			shift
			exec bash "${SCRIPT_DIR}/scripts/pi/deploy_ops_gui.sh" "$@"
			;;
		openocd|kill-openocd|load|uart)
			#STLINK_HOST=pi → ST-LINK plugged into the Pi; local (default) → this machine.
			if [[ "${STLINK_HOST:-local}" == pi ]]; then
				case "$1" in
					openocd) exec bash "${SCRIPT_DIR}/scripts/pi/remote_gdb.sh" openocd ;;
					kill-openocd) exec bash "${SCRIPT_DIR}/scripts/pi/remote_gdb.sh" kill-openocd ;;
					load)
						shift
						BUILD_DIR="${SCRIPT_DIR}/build/scons" exec bash "${SCRIPT_DIR}/scripts/pi/remote_gdb.sh" load "$@"
						;;
					uart)
						shift
						exec bash "${SCRIPT_DIR}/scripts/pi/remote_gdb.sh" uart "$@"
						;;
				esac
			fi
			BUILD_DIR="${SCRIPT_DIR}/build/scons" exec bash "${SCRIPT_DIR}/run.sh" "$@"
			;;
		loadsemi|debug|debugsemi|run|semi|swo|decode|analyzer|imager)
			BUILD_DIR="${SCRIPT_DIR}/build/scons" exec bash "${SCRIPT_DIR}/run.sh" "$@"
			;;
		-h|--help|help)
			usage
			exit 0
			;;
		*)
			arguments+=("$1")
			shift
			;;
	esac
done

# Size of one ELF as "text=... data=... bss=..." (bytes): arm-none-eabi-size for the board, size for pc
elf_size() {
	local elf="$1" tool=size
	[[ "$elf" == */pc/* ]] || tool="${SCRIPT_DIR}/tools/gcc-arm-none-eabi-10.3-2021.10/bin/arm-none-eabi-size"
	[[ -x "$tool" ]] || tool="$(command -v "$(basename "$tool")" || true)"
	[[ -n "$tool" ]] || return 0
	"$tool" -B "$elf" | awk 'NR == 2 { printf "text=%s data=%s bss=%s", $1, $2, $3 }'
}

# After scons: which images it rebuilt, or that everything was already up to date. SCons compares
# file contents, so an unsaved editor buffer or a change that leaves the object code the same
# (a comment at the end of a file) rebuilds nothing.
build_summary() {
	local marker="$1" elf rebuilt=0
	shopt -s nullglob
	for elf in "${SCRIPT_DIR}"/build/scons/*/firmware*.elf; do
		if [[ "$elf" -nt "$marker" ]]; then
			printf '  rebuilt  %-28s %s\n' "${elf#"${SCRIPT_DIR}"/build/scons/}" "$(elf_size "$elf")"
			rebuilt=1
		fi
	done
	shopt -u nullglob
	(( rebuilt )) || echo "Up to date: no source changed since the last build (are your edits saved?)"
}

# Default: pass remaining arguments to scons
marker="$(mktemp)"
trap 'rm -f "$marker"' EXIT
"$PYTHON" "$SCONS" -Q "${arguments[@]:-}"
build_summary "$marker"
