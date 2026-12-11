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
  debug <build_id>       - flash and debug in gdb -tui (needs openocd running, except pc)
  debugsemi <build_id>   - same for firmware_semi.elf  (needs openocd running)
  run <build_id>         - run the host ELF (pc), no board or openocd
  uart [options]         - serial console: show, log (build/logs/), --expect checks, --decode <build_id>;
                           see '$(basename "$0") uart --help'. Close gtkterm first
  semi <build_id> [options] - semihosting console: starts openocd, flashes firmware_semi.elf and shows
                           its output like uart (log in build/logs/semi_*, --expect, --decode <build_id>).
                           Stop any other openocd first; Ctrl-C stops both
  decode <build_id> [log] - turn a fault dump (pasted, or a log file) into function, file:line and
                           source text, using the ELF that matches the dump's build ID; no board needed
  analyzer               - run logic analyzer AppImage

Board workflow:
  1. Connect the Nucleo over USB (ST-LINK).
  2. Terminal 1: $(basename "$0") openocd   - keep it running.
  3. Terminal 2: $(basename "$0") load|loadsemi|debug|debugsemi <build_id>
  load stops openocd when it finishes (monitor exit), so start it again before the next load.
  loadsemi, debug and debugsemi leave it running: a semihosting image needs it for every log line.
  Output: printf goes to the ST-LINK serial port (115200) for load/debug,
  and to the openocd terminal for loadsemi/debugsemi. 'semi <build_id>' does openocd + loadsemi in one.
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

# True when something listens on the GDB port; false when it doesn't or 'ss' can't tell
openocd_listening() {
    command_exists ss || return 1
    ss -ltn 2>/dev/null | grep -q ':3333 '
}

# semi: OpenOCD prints the semihosting output, so start it here with its output going into the
# UART tool, and flash firmware_semi.elf once it listens. flash_semi.gdb leaves OpenOCD running.
semihosting_console() {
    local build_id="$1"; shift
    local script="${BUILD_DIR}/${build_id}/flash_semi.gdb" elf="${BUILD_DIR}/${build_id}/firmware_semi.elf"
    local tool="${REPO_ROOT}/scripts/uart.py"
    [[ -f "$script" && -f "$elf" ]] || die "no semihosting build for '${build_id}' in ${BUILD_DIR} (board targets only)"
    [[ -n "$ARM_GCC_GDB" ]] || die "arm-none-eabi-gdb not found; set ARM_GCC_GDB or install gcc-arm-none-eabi"
    command_exists openocd || die "openocd not found"
    command_exists python3 || die "python3 not found"
    [[ -f "$tool" ]] || die "UART tool not found: $tool"
    openocd_listening && die "OpenOCD is already running on localhost:3333. Stop it first: semi starts its own to read the output"

    local flash_log
    flash_log="$(mktemp)"
    (
        for _ in {1..50}; do openocd_listening && break; sleep 0.1; done
        if "${ARM_GCC_GDB}" -batch -q --command="$script" "$elf" >"$flash_log" 2>&1; then
            echo "semi: flashed ${elf#"${REPO_ROOT}"/}" >&2
        else
            echo "semi: flashing failed:" >&2
            cat "$flash_log" >&2
        fi
    ) &
    local flasher=$!

    #OpenOCD is stopped here when the tool ends first (--expect passed, --fail, timeout)
    local openocd_out openocd_pid status=0
    exec {openocd_out}< <(exec openocd -f board/st_nucleo_h743zi.cfg 2>&1)
    openocd_pid=$!
    python3 "$tool" --port - --log-prefix semi "$@" <&"$openocd_out" || status=$?
    kill "$openocd_pid" "$flasher" 2>/dev/null || true
    exec {openocd_out}<&-
    rm -f "$flash_log"
    return "$status"
}

# Binutils next to the ARM gdb (vendored toolchain), else from PATH
arm_tool() {
    local tool="${ARM_GCC_PATH%/}/arm-none-eabi-$1"
    [[ -x "$tool" ]] || tool="$(command -v "arm-none-eabi-$1" || true)"
    [[ -n "$tool" ]] || die "arm-none-eabi-$1 not found; set ARM_GCC_PATH"
    echo "$tool"
}

# Prints "<label> <addr>  <function> at <file>:<line>" and the source line.
# Return addresses (LR, trace) point after the call, so look up addr-2 to land on the BL itself.
decode_address() {
    local elf="$1" label="$2" addr="$3" is_return="$4" addr2line="$5"
    local value=$((addr))
    if (( value >= 0xF0000000 )); then
        printf '  %-5s %s  EXC_RETURN value: the interrupted code was an exception handler (LR still held its EXC_RETURN)\n' "$label" "$addr"
        return
    fi
    local lookup=$(( value & ~1 ))
    (( is_return )) && lookup=$(( lookup - 2 ))
    local where
    where="$("$addr2line" -f -p -C -e "$elf" "$(printf '0x%08x' "$lookup")" | sed 's/ (discriminator [0-9]*)//')"
    printf '  %-5s %s  %s\n' "$label" "$addr" "${where//${REPO_ROOT}\//}"

    local file_line="${where##* at }" file line
    file="${file_line%:*}"
    line="${file_line##*:}"
    [[ -f "$file" ]] || file="${REPO_ROOT}/${file}"
    if [[ -f "$file" && "$line" =~ ^[0-9]+$ ]]; then
        printf '          %s\n' "$(sed -n "${line}{s/^[[:space:]]*//;p;}" "$file")"
    fi
}

# Reads a fault dump (file argument or stdin), picks the ELF whose build ID matches the "build=" line,
# and decodes PC, LR and the trace addresses to function, file:line and source text.
decode_fault() {
    local build_id="$1" input="${2:-}"
    local dir="${BUILD_DIR}/${build_id}"
    [[ -d "$dir" ]] || die "no build output for '${build_id}' in ${BUILD_DIR}"
    local addr2line readelf
    addr2line="$(arm_tool addr2line)"
    readelf="$(arm_tool readelf)"

    local log
    if [[ -n "$input" ]]; then
        log="$(cat -- "$input")"
    else
        [[ -t 0 ]] && echo "Paste the fault lines from the serial/openocd terminal, then press Ctrl-D:" >&2
        log="$(cat)"
    fi
    # drop ANSI colours and CR
    log="$(sed 's/\x1b\[[0-9;]*m//g; s/\r$//' <<<"$log")"
    grep -q 'fault' <<<"$log" || die "no 'fault' lines in the input"

    local want elf="" candidate
    want="$(grep -oE 'build=[0-9a-f]{8}' <<<"$log" | tail -n 1 | cut -d= -f2 || true)"
    for candidate in "${dir}/firmware.elf" "${dir}/firmware_semi.elf"; do
        [[ -f "$candidate" && -n "$want" ]] || continue
        if "$readelf" -n "$candidate" | grep -q "Build ID: ${want}"; then
            elf="$candidate"
        fi
    done
    if [[ -z "$elf" ]]; then
        elf="${dir}/firmware.elf"
        if [[ -n "$want" ]]; then
            echo "WARNING: no ELF in ${dir} has build ${want}; the board runs a different build. Rebuild/reflash, or the lines below are wrong." >&2
        else
            echo "WARNING: no build= line in the input, assuming ${elf}" >&2
        fi
    fi
    echo "ELF: ${elf}"
    echo
    echo "Cause:"
    grep -E 'fault +: ' <<<"$log" | sed -E 's/^.*fault +: //' | grep -vE '^ *(R0|R12|trace|build)=?' | sed 's/^ */  /'
    echo
    echo "Code:"
    local pc lr addr
    pc="$(grep -oE 'PC=0x[0-9a-fA-F]+' <<<"$log" | tail -n 1 | cut -d= -f2 || true)"
    lr="$(grep -oE 'LR=0x[0-9a-fA-F]+' <<<"$log" | tail -n 1 | cut -d= -f2 || true)"
    [[ -n "$pc" ]] && decode_address "$elf" "PC" "$pc" 0 "$addr2line"
    [[ -n "$lr" ]] && decode_address "$elf" "LR" "$lr" 1 "$addr2line"
    local trace
    trace="$(grep -E 'fault +: +trace' <<<"$log" | tail -n 1 | grep -oE '0x[0-9a-fA-F]{8}' || true)"
    if [[ -n "$trace" ]]; then
        echo
        echo "Possible call chain (return addresses found on the stack, innermost first):"
        while IFS= read -r addr; do
            decode_address "$elf" "<-" "$addr" 1 "$addr2line"
        done <<<"$trace"
    fi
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
        if [[ "$build_id" == pc* ]]; then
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
    uart)
        tool="${REPO_ROOT}/scripts/uart.py"
        [[ -f "$tool" ]] || die "UART tool not found: $tool"
        command_exists python3 || die "python3 not found"
        exec python3 "$tool" "$@"
        ;;
    semi)
        build_id="${1:-}"
        [[ -n "$build_id" ]] || die "semi requires a build id"
        shift
        semihosting_console "$build_id" "$@"
        ;;
    decode)
        build_id="${1:-}"
        [[ -n "$build_id" ]] || die "decode requires a build id"
        decode_fault "$build_id" "${2:-}"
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
