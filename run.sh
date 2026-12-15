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
  kill-openocd           - stop every openocd process (killall); useful before a fresh openocd/semi/swo
  load <build_id>        - flash firmware.elf          (needs openocd running)
  debug <build_id>       - flash and debug in gdb -tui (needs openocd running, except pc)
  run <build_id>         - run the host ELF (pc), no board or openocd
  uart [options]         - serial console (LOG_OUT=uart builds): show, log (build/logs/), --expect
                           checks, --decode <build_id>; see '$(basename "$0") uart --help'. Close gtkterm first
  semi <build_id> [options] - semihosting console (LOG_OUT=semi builds): starts openocd, flashes
                           firmware.elf and shows its output like uart (log in build/logs/semi_*).
                           Stop any other openocd first; Ctrl-C stops both
  swo <build_id> [options]  - SWO console (LOG_OUT=swo builds): the same, with openocd capturing the
                           SWO pin and scripts/swo.py decoding it (log in build/logs/swo_*)
  decode <build_id> [log] - turn a fault dump (pasted, or a log file) into function, file:line and
                           source text, using the ELF that matches the dump's build ID; no board needed
  coverage-dump <build_id> - halt a COVERAGE=1 image, call firmware_gcov_dump() via GDB
                           (OpenOCD semihosting writes .gcda on the host)
  analyzer               - run logic analyzer AppImage
  imager                 - run Raspberry Pi Imager AppImage (local; not committed)

Board workflow:
  1. Connect the Nucleo over USB (ST-LINK).
  2. Terminal 1: $(basename "$0") openocd   - keep it running.
  3. Terminal 2: $(basename "$0") load|debug <build_id>
  Where printf and log lines go is chosen at build time with LOG_OUT=uart|semi|swo:
    uart (default)  ST-LINK serial port, 115200; read it with '$(basename "$0") uart'.
                    load stops openocd when it finishes (monitor exit), so start it again before the next load.
    semi            the openocd terminal; load leaves openocd running (it answers every log line).
                    '$(basename "$0") semi <build_id>' does openocd + load + console in one terminal.
    swo             the SWO pin; '$(basename "$0") swo <build_id>' does openocd + load + console.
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

# One value (LOG_OUT, CLOCK) of the options an image was built with: build_info.txt next to it
build_info() {
    local build_id="$1" key="$2" file="${BUILD_DIR}/$1/build_info.txt"
    [[ -f "$file" ]] || return 0
    sed -n "s/^${key}=//p" "$file"
}

# Remove H7/board .gcda so the next coverage dump is not merged with a previous run.
# Mirrors the trees in scripts/coverage_report.sh / scripts/gui/server.py board_gcda().
clear_board_gcda() {
    local root="${BUILD_DIR}/libs" n=0
    local dir
    for dir in \
        "${root}/app/h7" "${root}/services/h7" "${root}/bsp/h7" "${root}/os/rtos" \
        "${BUILD_DIR}/h7-rtos/bsp/h7/startup" "${BUILD_DIR}/h7-free/bsp/h7/startup"
    do
        [[ -d "$dir" ]] || continue
        while IFS= read -r -d '' f; do
            rm -f "$f"
            n=$((n + 1))
        done < <(find "$dir" -name '*.gcda' -print0 2>/dev/null)
    done
    echo "coverage-dump: cleared ${n} board .gcda"
}

# OpenOCD semihosting can write /tmp but often fails under $HOME. Firmware sets
# GCOV_PREFIX=/tmp/firmware_gcda; scripts/gcov_staging.sh mirrors dirs / copies back.
GCOV_STAGING="${GCOV_STAGING:-/tmp/firmware_gcda}"
GCOV_STAGING_SH="${REPO_ROOT}/scripts/gcov_staging.sh"

# The semi and swo consoles only work with an image whose log output is theirs
require_log_out() {
    local build_id="$1" want="$2" have
    [[ -f "${BUILD_DIR}/${build_id}/firmware.elf" ]] || die "no build for '${build_id}' in ${BUILD_DIR}"
    have="$(build_info "$build_id" LOG_OUT)"
    [[ -n "$have" ]] || die "${build_id} has no build_info.txt (built before LOG_OUT existed); rebuild: ./build.sh LOG_OUT=${want} ${build_id}"
    [[ "$have" == "$want" ]] || die "${build_id} was built with LOG_OUT=${have}; rebuild for this console: ./build.sh LOG_OUT=${want} ${build_id}"
}

# Flashes firmware.elf once OpenOCD listens, in the background; prints the PID.
# flash.gdb of a semi or swo build leaves OpenOCD running.
flash_when_listening() {
    local kind="$1" build_id="$2"
    local script="${BUILD_DIR}/${build_id}/flash.gdb" elf="${BUILD_DIR}/${build_id}/firmware.elf"
    (
        local flash_log
        flash_log="$(mktemp)"
        for _ in {1..50}; do openocd_listening && break; sleep 0.1; done
        if "${ARM_GCC_GDB}" -batch -q --command="$script" "$elf" >"$flash_log" 2>&1; then
            echo "${kind}: flashed ${elf#"${REPO_ROOT}"/}" >&2
        else
            echo "${kind}: flashing failed:" >&2
            cat "$flash_log" >&2
        fi
        rm -f "$flash_log"
    ) >&2 &
    echo $!
}

console_checks() {
    local kind="$1" build_id="$2"
    require_log_out "$build_id" "$kind"
    [[ -n "$ARM_GCC_GDB" ]] || die "arm-none-eabi-gdb not found; set ARM_GCC_GDB or install gcc-arm-none-eabi"
    command_exists openocd || die "openocd not found"
    command_exists python3 || die "python3 not found"
    [[ -f "${REPO_ROOT}/scripts/uart.py" ]] || die "UART tool not found: ${REPO_ROOT}/scripts/uart.py"
    openocd_listening && die "OpenOCD is already running on localhost:3333. Stop it first: ${kind} starts its own to read the output"
    return 0
}

# semi: OpenOCD prints the semihosting output, so start it here with its output going into the
# UART tool, and flash once it listens
semihosting_console() {
    local build_id="$1"; shift
    console_checks semi "$build_id"
    local flasher
    flasher="$(flash_when_listening semi "$build_id")"

    #OpenOCD is stopped here when the tool ends first (--expect passed, --fail, timeout)
    local openocd_out openocd_pid status=0
    exec {openocd_out}< <(exec openocd -f board/st_nucleo_h743zi.cfg 2>&1)
    openocd_pid=$!
    python3 "${REPO_ROOT}/scripts/uart.py" --port - --log-prefix semi "$@" <&"$openocd_out" || status=$?
    kill "$openocd_pid" "$flasher" 2>/dev/null || true
    exec {openocd_out}<&-
    return "$status"
}

# swo: OpenOCD writes the raw SWO capture into a FIFO, scripts/swo.py turns the ITM packets back
# into text for the UART tool. OpenOCD's own output goes to a file, shown if it stops early.
# SWO_OPENOCD_CMD replaces the capture command (OpenOCD Tcl, ';' between commands), for another
# OpenOCD version or adapter; @FIFO@, @TRACECLK@ and @SWOFREQ@ in it are filled in.
SWO_FREQ="${SWO_FREQ:-2000000}"
swo_console() {
    local build_id="$1"; shift
    console_checks swo "$build_id"
    local traceclk
    case "$(build_info "$build_id" CLOCK)" in
        hsi) traceclk=64000000 ;;
        *)   traceclk=400000000 ;;
    esac

    local dir fifo openocd_log capture
    dir="$(mktemp -d)"
    fifo="${dir}/swo.fifo"
    openocd_log="${dir}/openocd.log"
    mkfifo "$fifo"
    #The H7's SWO pin is driven by the SWO unit at 0x5C003000 (CPU view), not the Cortex-M7 TPIU
    #that 'tpiu config' picks (no UART/NRZ there). The trace clocks (DBGMCU_CR TRACECLKEN,
    #D1DBGCKEN, D3DBGCKEN) go on first so OpenOCD can read the unit before the firmware runs.
    #The ST-LINK (HLA) captures the pin and OpenOCD writes it to the FIFO.
    local default_capture='mmw 0x5C001004 0x00700000 0; swo create fw.swo -dap stm32h7x.dap -ap-num 0 -baseaddr 0x5C003000; fw.swo configure -protocol uart -traceclk @TRACECLK@ -pin-freq @SWOFREQ@ -output @FIFO@ -formatter off; fw.swo enable'
    capture="${SWO_OPENOCD_CMD:-$default_capture}"
    capture="${capture//@FIFO@/${fifo}}"
    capture="${capture//@TRACECLK@/${traceclk}}"
    capture="${capture//@SWOFREQ@/${SWO_FREQ}}"

    openocd -f board/st_nucleo_h743zi.cfg -c init -c "$capture" >"$openocd_log" 2>&1 &
    local openocd_pid=$!
    local flasher
    flasher="$(flash_when_listening swo "$build_id")"
    #If OpenOCD stops before opening the FIFO, open it once ourselves so the decoder sees the end
    (
        while kill -0 "$openocd_pid" 2>/dev/null; do sleep 0.2; done
        echo "swo: openocd stopped:" >&2
        tail -n 20 "$openocd_log" >&2
        : >"$fifo"
    ) &
    local watcher=$!

    local status=0
    python3 "${REPO_ROOT}/scripts/swo.py" --input "$fifo" \
        | python3 "${REPO_ROOT}/scripts/uart.py" --port - --log-prefix swo "$@" || status=$?
    kill "$watcher" "$openocd_pid" "$flasher" 2>/dev/null || true
    wait "$openocd_pid" 2>/dev/null || true
    rm -rf "$dir"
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

# Reads a fault dump (file argument or stdin), checks firmware.elf's build ID against the "build=" line,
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
    candidate="${dir}/firmware.elf"
    if [[ -f "$candidate" && -n "$want" ]] && "$readelf" -n "$candidate" | grep -q "Build ID: ${want}"; then
        elf="$candidate"
    fi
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
        #Semihosting for LOG_OUT=semi / coverage attach; fileio stays off until
        #./build.sh coverage dump enables it with GDB connected (else SYS_OPEN hangs).
        openocd -f board/st_nucleo_h743zi.cfg -c init -c "arm semihosting enable"
        ;;
    kill-openocd)
        pids="$(pgrep -x openocd || true)"
        if [[ -z "$pids" ]]; then
            echo "kill-openocd: no openocd process"
        else
            echo "kill-openocd: stopping pid(s) $pids"
            killall openocd || die "kill-openocd: killall failed"
            #Wait until the GDB port is free so the next openocd can bind
            for _ in {1..50}; do openocd_listening || break; sleep 0.1; done
            openocd_listening && die "kill-openocd: still listening on :3333"
            echo "kill-openocd: stopped"
        fi
        ;;
    load)
        build_id="${1:-}"
        [[ -n "$build_id" ]] || die "load requires a build id"
        [[ -n "$ARM_GCC_GDB" ]] || die "arm-none-eabi-gdb not found; set ARM_GCC_GDB or install gcc-arm-none-eabi"
        require_openocd
        "${ARM_GCC_GDB}" --command="${BUILD_DIR}/${build_id}/flash.gdb" "${BUILD_DIR}/${build_id}/firmware.elf"
        ;;
    loadsemi|debugsemi)
        die "${action} is gone: there is one image now. Build it with ./build.sh LOG_OUT=semi, then use ${action%semi} (or semi <build_id> for openocd + load + console)"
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
    swo)
        build_id="${1:-}"
        [[ -n "$build_id" ]] || die "swo requires a build id"
        shift
        swo_console "$build_id" "$@"
        ;;
    decode)
        build_id="${1:-}"
        [[ -n "$build_id" ]] || die "decode requires a build id"
        decode_fault "$build_id" "${2:-}"
        ;;
    coverage-dump)
        build_id="${1:-}"
        [[ -n "$build_id" ]] || die "coverage-dump requires a build id"
        [[ -n "$ARM_GCC_GDB" ]] || die "arm-none-eabi-gdb not found; set ARM_GCC_GDB or install gcc-arm-none-eabi"
        #ST-LINK on Pi: GDB on PC → OpenOCD on OPENOCD_HOST (default .60). Else localhost.
        gdb_host="127.0.0.1"
        if [[ "${STLINK_HOST:-local}" == pi ]]; then
            gdb_host="${OPENOCD_HOST:-192.168.1.60}"
            if ! timeout 0.3 bash -c "echo >/dev/tcp/${gdb_host}/3333" 2>/dev/null; then
                echo "coverage-dump: OpenOCD not on ${gdb_host}:3333 — starting pi-openocd…"
                bash "${REPO_ROOT}/scripts/pi/remote_gdb.sh" openocd || \
                    die "could not start OpenOCD on Pi (ST-LINK). Try: ./build.sh pi-openocd"
            fi
        else
            require_openocd
        fi
        elf="${BUILD_DIR}/${build_id}/firmware.elf"
        script="${REPO_ROOT}/src/bsp/h7/gdb/coverage_dump.gdb"
        [[ -f "$elf" ]] || die "no build for '${build_id}' in ${BUILD_DIR}"
        [[ "$(build_info "$build_id" COVERAGE)" == "1" ]] || \
            die "${build_id} was not built with COVERAGE=1 (see build_info.txt)"
        [[ -f "$script" ]] || die "missing $script"
        #Drop stale board .gcda; stage /tmp dirs (OpenOCD writes there via GCOV_PREFIX)
        clear_board_gcda
        [[ -x "${GCOV_STAGING_SH}" ]] || chmod +x "${GCOV_STAGING_SH}"
        "${GCOV_STAGING_SH}" prepare "${BUILD_DIR}"
        dump_script="$script"
        if [[ "$gdb_host" != "127.0.0.1" ]]; then
            dump_script=$(mktemp)
            sed "s/localhost:3333/${gdb_host}:3333/" "$script" >"$dump_script"
        fi
        echo "coverage-dump: ${elf#"${REPO_ROOT}"/} → ${gdb_host}:3333 (in-RAM bundle → GDB dump memory → ${GCOV_STAGING})"
        dump_t0=$(date +%s)
        set +e
        timeout --signal=INT --kill-after=10 60 "${ARM_GCC_GDB}" -batch -nx -quiet \
            --command="$dump_script" "$elf"
        dump_status=$?
        set -e
        [[ "$dump_script" != "$script" ]] && rm -f "$dump_script"
        dump_secs=$(( $(date +%s) - dump_t0 ))
        if (( dump_secs >= 60 )); then
            dump_took="$((dump_secs / 60))m$((dump_secs % 60))s"
        else
            dump_took="${dump_secs}s"
        fi
        echo -e 'resume\n' | nc -w 1 "${gdb_host}" 4444 >/dev/null 2>&1 || true
        "${GCOV_STAGING_SH}" relocate "${BUILD_DIR}"
        n_gcda=0
        for dir in \
            "${BUILD_DIR}/libs/app/h7" "${BUILD_DIR}/libs/services/h7" \
            "${BUILD_DIR}/libs/bsp/h7" "${BUILD_DIR}/libs/os/rtos" \
            "${BUILD_DIR}/${build_id}/bsp/h7/startup"
        do
            [[ -d "$dir" ]] || continue
            n_gcda=$((n_gcda + $(find "$dir" -name '*.gcda' 2>/dev/null | wc -l)))
        done
        if [[ "$dump_status" -eq 0 ]]; then
            echo "coverage-dump: finished (${n_gcda} .gcda) in ${dump_took} — next: ./build.sh coverage board  (or GUI Board report)"
        elif [[ "$dump_status" -eq 124 ]] || [[ "$dump_status" -eq 137 ]]; then
            echo "coverage-dump: GDB timed out after ${dump_took} with ${n_gcda} .gcda written — next: ./build.sh coverage board" >&2
        else
            die "coverage-dump: gdb failed after ${dump_took} (exit $dump_status, ${n_gcda} .gcda)"
        fi
        ;;
    analyzer)
        # Prefer a newer local AppImage if present; 2.4.29 is the LFS-tracked default in-repo.
        # Do not git-add AppImages as normal blobs (GitHub 100 MB limit) — use Git LFS or keep local-only.
        app=""
        for candidate in \
            "${REPO_ROOT}/tools/logic_analyzer/Logic-2.4.51-linux-x64.AppImage" \
            "${REPO_ROOT}/tools/logic_analyzer/Logic-2.4.29-linux-x64.AppImage"
        do
            if [[ -x "$candidate" ]]; then
                app="$candidate"
                break
            fi
        done
        [[ -n "$app" ]] || die "Logic analyzer AppImage not found under tools/logic_analyzer/ (need 2.4.51 or 2.4.29)"
        "$app"
        ;;
    imager)
        # Raspberry Pi Imager — keep AppImage local (do not commit). Prefer tools/rpi_imager/, then ~/Desktop.
        app=""
        shopt -s nullglob
        candidates=(
            "${REPO_ROOT}/tools/rpi_imager/"imager_*.AppImage
            "${REPO_ROOT}/tools/rpi_imager/"*.AppImage
            "${HOME}/Desktop/"imager_*.AppImage
        )
        shopt -u nullglob
        # Prefer highest version-looking name last sort
        if ((${#candidates[@]} > 0)); then
            mapfile -t sorted < <(printf '%s\n' "${candidates[@]}" | sort -V)
            for candidate in "${sorted[@]}"; do
                [[ -f "$candidate" ]] || continue
                chmod +x "$candidate" 2>/dev/null || true
                if [[ -x "$candidate" ]]; then
                    app="$candidate"
                fi
            done
        fi
        [[ -n "$app" ]] || die "Raspberry Pi Imager AppImage not found. Download ≥2.0 from https://www.raspberrypi.com/software/ into tools/rpi_imager/ or ~/Desktop (e.g. imager_2.0.12_amd64.AppImage). Do not use apt 1.7."
        echo "imager: $app" >&2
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
