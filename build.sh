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
  openocd               - run openocd with board config
  load <target_id>      - load flash using arm-none-eabi-gdb
  loadsemi <target_id>  - load semi-hosting flash
  debug <target_id>     - debug firmware (uses gdb for x86 target)
  debugsemi <target_id> - debug semi-hosting firmware
  run <target_id>       - run built ELF on host (x86 targets)
  analyzer              - run logic analyzer appimage
  help                  - show this message

  openocd, load, loadsemi, debug, debugsemi, run and analyzer are handled by run.sh.

Build options (passed to scons):
  DEMO=<name>           - experiment: none, fault_undef, fault_invstate, fault_div0,
                          fault_div0_task, fpu_tasks, mco2 (see SConstruct)

Environment variables:
  PYTHON, SCONS, ARM_GCC_PATH, ARM_GCC_GDB
EOF
}

# Runtime flags with defaults
VERBOSE=${VERBOSE:-0}
DRY_RUN=${DRY_RUN:-0}

# Parse options (short and long) using getopt. Supported options:
# -h|--help, -c|--clean, -v|--verbose, -n|--dry-run, -t|--toolchain <path>, -g|--gdb <path>
if command -v getopt >/dev/null 2>&1; then
	PARSED=$(getopt -o hcvnt:g: -l help,clean,verbose,dry-run,toolchain:,gdb: -- "$@") || {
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
		openocd|load|loadsemi|debug|debugsemi|run|analyzer)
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

# Default: pass remaining arguments to scons
"$PYTHON" "$SCONS" -Q "${arguments[@]:-}"
