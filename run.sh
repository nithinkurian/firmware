#!/usr/bin/env bash

set -euo pipefail
IFS=$'\n\t'

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

# Determine repository root (REPO_ROOT): prefer git, otherwise search upward for SConstruct or .git
if command -v git >/dev/null 2>&1; then
    REPO_ROOT=$(git -C "$SCRIPT_DIR" rev-parse --show-toplevel 2>/dev/null || true)
else
    REPO_ROOT=""
fi
if [[ -z "${REPO_ROOT:-}" ]]; then
    cur="$SCRIPT_DIR"
    while [[ "$cur" != "/" && -n "$cur" ]]; do
        if [[ -f "$cur/SConstruct" || -d "$cur/.git" ]]; then
            REPO_ROOT="$cur"
            break
        fi
        cur="$(dirname "$cur")"
    done
fi
# Fallback: parent of script (closest reasonable default)
if [[ -z "${REPO_ROOT:-}" ]]; then
    REPO_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
fi
# Directory holding the <build_id>/ folders: build/scons when run from the repo root,
# otherwise the script's own folder (the copy installed in build/scons or a CI artifact)
if [[ -z "${BUILD_DIR:-}" ]]; then
    if [[ -d "$SCRIPT_DIR/build/scons" ]]; then
        BUILD_DIR="$SCRIPT_DIR/build/scons"
    else
        BUILD_DIR="$SCRIPT_DIR"
    fi
fi
ARM_GCC_PATH="${ARM_GCC_PATH:-${REPO_ROOT}/tools/gcc-arm-none-eabi-10.3-2021.10/bin/}"
ARM_GCC_GDB="${ARM_GCC_GDB:-${ARM_GCC_PATH%/}/arm-none-eabi-gdb}"

if [[ ! -x "$ARM_GCC_GDB" ]]; then
    ARM_GCC_GDB="$(command -v arm-none-eabi-gdb || true)"
fi

command_exists() { command -v "$1" >/dev/null 2>&1; }

die() { echo "ERROR: $*" >&2; exit 1; }

usage() {
    cat <<EOF
Usage: $(basename "$0") <action> [args]

Actions:
  openocd                - run openocd with board/st_nucleo_h743zi.cfg (GDB server on localhost:3333)
  load <build_id>        - flash firmware.elf          (needs openocd running)
  loadsemi <build_id>    - flash firmware_semi.elf     (needs openocd running)
  debug <build_id>       - flash and debug in gdb -tui (needs openocd running, except X8664______PTHRE_001)
  debugsemi <build_id>   - same for firmware_semi.elf  (needs openocd running)
  run <build_id>         - run the host ELF (X8664______PTHRE_001), no board or openocd
  analyzer               - run logic analyzer AppImage

Board workflow:
  1. Connect the Nucleo over USB (ST-LINK).
  2. Terminal 1: $(basename "$0") openocd   - keep it running.
  3. Terminal 2: $(basename "$0") load|loadsemi|debug|debugsemi <build_id>
  load and loadsemi stop openocd when they finish (monitor exit), so start it again before the next load.
  debug and debugsemi leave it running.
  Output: printf goes to the ST-LINK serial port (115200) for load/debug,
  and to the openocd terminal for loadsemi/debugsemi.
EOF
}

# GDB scripts connect to OpenOCD on localhost:3333; fail early with a hint if it isn't listening.
# Skipped when 'ss' is unavailable or fails, so it never blocks a working setup.
require_openocd() {
    command_exists ss || return 0
    local listeners
    listeners="$(ss -ltn 2>/dev/null)" || return 0
    grep -q ':3333 ' <<<"$listeners" || die "OpenOCD is not running on localhost:3333. Start it first in another terminal: ./build.sh openocd"
}

if [[ $# -lt 1 ]]; then
    usage
    exit 0
fi

action="$1"; shift || true
case "$action" in
    openocd)
        command_exists openocd || die "openocd not found"
        openocd -f board/st_nucleo_h743zi.cfg
        ;;
    load)
        build_id="${1:-}"
        [[ -n "$build_id" ]] || die "load requires a build id"
        [[ -n "$ARM_GCC_GDB" ]] || die "arm-none-eabi-gdb not found; set ARM_GCC_GDB or install gcc-arm-none-eabi"
        require_openocd
        "${ARM_GCC_GDB}" --command="${BUILD_DIR}/${build_id}/flash.gdb" "${BUILD_DIR}/${build_id}/firmware.elf"
        ;;
    loadsemi)
        build_id="${1:-}"
        [[ -n "$build_id" ]] || die "loadsemi requires a build id"
        [[ -n "$ARM_GCC_GDB" ]] || die "arm-none-eabi-gdb not found; set ARM_GCC_GDB or install gcc-arm-none-eabi"
        require_openocd
        "${ARM_GCC_GDB}" --command="${BUILD_DIR}/${build_id}/flash_semi.gdb" "${BUILD_DIR}/${build_id}/firmware_semi.elf"
        ;;
    debug)
        build_id="${1:-}"
        [[ -n "$build_id" ]] || die "debug requires a build id"
        if [[ "$build_id" == "X8664______PTHRE_001" ]]; then
            command_exists gdb || die "gdb not found"
            gdb -tui "${BUILD_DIR}/${build_id}/firmware.elf"
        else
            [[ -n "$ARM_GCC_GDB" ]] || die "arm-none-eabi-gdb not found; set ARM_GCC_GDB or install gcc-arm-none-eabi"
            require_openocd
            "${ARM_GCC_GDB}" --command="${BUILD_DIR}/${build_id}/debug.gdb" -tui "${BUILD_DIR}/${build_id}/firmware.elf"
        fi
        ;;
    debugsemi)
        build_id="${1:-}"
        [[ -n "$build_id" ]] || die "debugsemi requires a build id"
        [[ -n "$ARM_GCC_GDB" ]] || die "arm-none-eabi-gdb not found; set ARM_GCC_GDB or install gcc-arm-none-eabi"
        require_openocd
        "${ARM_GCC_GDB}" --command="${BUILD_DIR}/${build_id}/debug_semi.gdb" -tui "${BUILD_DIR}/${build_id}/firmware_semi.elf"
        ;;
    run)
        build_id="${1:-}"
        [[ -n "$build_id" ]] || die "run requires a build id"
        elf="${BUILD_DIR}/${build_id}/firmware.elf"
        [[ -f "$elf" ]] || die "ELF not found: $elf"
        if [[ ! -x "$elf" ]]; then
            echo "Warning: $elf is not executable; attempting to run anyway"
        fi
        "$elf"
        ;;
    analyzer)
        app="${REPO_ROOT}/tools/logic_analyzer/Logic-2.4.29-linux-x64.AppImage"
        [[ -x "$app" ]] || die "Logic analyzer not found or not executable: $app"
        "$app"
        ;;
    -h|--help|help)
        usage
        ;;
    *)
        echo "Unknown action: $action" >&2
        usage
        exit 2
        ;;
esac
