#!/usr/bin/env bash
# cppcheck + MISRA subset + no-heap-after-init grep for first-party code.
# Docs: docs/guides/coding_standard.md
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

die() { echo "static_analysis: $*" >&2; exit 1; }

command -v cppcheck >/dev/null 2>&1 || die "cppcheck not installed (sudo apt install cppcheck)"
# Ubuntu packages put cfg/addons under /usr/lib/.../cppcheck; a broken extract-only install fails here
if [[ ! -f /usr/lib/x86_64-linux-gnu/cppcheck/cfg/std.cfg && ! -f /usr/share/cppcheck/cfg/std.cfg ]]; then
	die "cppcheck data files missing (reinstall: sudo apt install --reinstall cppcheck)"
fi

INCLUDES=(
	-Isrc/os/include
	-Isrc/os/kernel/include
	-Isrc/os/rtos/include
	-Isrc/os/pthread/include
	-Isrc/services/include
	-Isrc/bsp/include
	-Isrc/app/include
	-Isrc/bsp/h7/include
)

FIRST_PARTY=(
	src/app
	src/services
	src/os/init_phase.c
	src/os/include
	src/os/kernel
	src/os/rtos
	src/os/pthread
	src/os/free/freertos.c
	src/os/free/freertos_hook.c
	src/bsp/include
	src/bsp/pc
	src/bsp/h7
)

echo "=== heap policy (no malloc outside allowed create sites) ==="
# Direct heap in app/services/bsp (except newlib syscalls) is forbidden
if grep -RIn --include='*.c' --include='*.h' -E '\b(malloc|calloc|realloc|pvPortMalloc)\s*\(' \
	src/app src/services src/bsp/pc src/bsp/include \
	src/bsp/h7/drv src/bsp/h7/hal_*.c src/bsp/h7/dma*.c src/bsp/h7/gpio*.c 2>/dev/null \
	| grep -v 'syscalls\.c'; then
	die "heap call in app/services/bsp (only kernel/FreeRTOS create paths may allocate)"
fi
# Kernel: malloc only in create_* files we already gate
while IFS= read -r line; do
	file=${line%%:*}
	base=$(basename "$file")
	case "$base" in
		queue.c|mutex.c|semaphore.c) ;;
		*) echo "$line"; die "unexpected malloc in $file (only queue/mutex/semaphore create)" ;;
	esac
done < <(grep -RIn --include='*.c' -E '\bmalloc\s*\(' src/os/kernel || true)

echo "=== cppcheck (warning/style/performance/portability) ==="
cppcheck --enable=warning,style,performance,portability \
	--error-exitcode=1 \
	--inline-suppr \
	--suppressions-list=test/cppcheck/suppressions.txt \
	--std=c11 \
	"${INCLUDES[@]}" \
	"${FIRST_PARTY[@]}"

echo "=== MISRA C:2012 subset (app + services; shell.c excluded — cppcheck misra.py crash on 7.4) ==="
# Must be a *.json path (extension required). rule-texts path is relative to repo root (cwd).
cppcheck --addon=test/cppcheck/misra.json \
	--error-exitcode=1 \
	--inline-suppr \
	--suppressions-list=test/cppcheck/misra_suppressions.txt \
	--suppress=missingIncludeSystem \
	--std=c11 \
	"${INCLUDES[@]}" \
	src/app/main.c src/app/demo.c src/app/status.c \
	src/services
# MISRA addon writes temporary *.dump next to sources; not kept
find src/app src/services -name '*.dump' -delete 2>/dev/null || true

echo "static_analysis: OK"
