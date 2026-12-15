#!/usr/bin/env bash
#gcovr reports for PC (unit + host image) or board (semihosting .gcda next to H7 objects).
#./build.sh coverage pc|board and test/run_tests.sh coverage both use this.
#Docs: docs/guides/coverage.md
set -euo pipefail
IFS=$'\n\t'

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"

die() { echo "ERROR: $*" >&2; exit 1; }

kind="${1:-}"
[[ "$kind" == pc || "$kind" == board ]] || {
	cat <<EOF >&2
Usage: $(basename "$0") pc|board

  pc     unit tests + COVERAGE=1 pc smoke, then gcovr → build/coverage/report/
  board  gcovr on build/scons/libs (after ./build.sh coverage dump) → build/coverage/board/
EOF
	exit 2
}

command -v gcovr >/dev/null 2>&1 || die "install gcovr (e.g. pip install --user gcovr)"

ARM_BIN="${ARM_GCC_PATH:-$ROOT/tools/gcc-arm-none-eabi-10.3-2021.10/bin}"
ARM_GCOV="${ARM_BIN%/}/arm-none-eabi-gcov"
[[ -x "$ARM_GCOV" ]] || ARM_GCOV="$(command -v arm-none-eabi-gcov || true)"

#H7 instrumented trees (exclude host pc/ and pthread/). syscalls.o lives under the target dir.
BOARD_LIBS=(
	"$ROOT/build/scons/libs/app/h7"
	"$ROOT/build/scons/libs/services/h7"
	"$ROOT/build/scons/libs/bsp/h7"
	"$ROOT/build/scons/libs/os/rtos"
	"$ROOT/build/scons/h7-rtos/bsp/h7/startup"
	"$ROOT/build/scons/h7-free/bsp/h7/startup"
)

gcovr_report() {
	local out="$1"
	shift
	mkdir -p "$out"
	gcovr --root . \
		--filter 'src/' \
		--exclude 'src/os/free/' \
		--exclude 'test/' \
		--txt "$out/summary.txt" \
		--html-details "$out/index.html" \
		"$@" || return 1
	echo "coverage: HTML $out/index.html"
	cat "$out/summary.txt"
}

if [[ "$kind" == board ]]; then
	[[ -n "$ARM_GCOV" && -x "$ARM_GCOV" ]] || die "arm-none-eabi-gcov not found (set ARM_GCC_PATH or install the toolchain under tools/)"
	existing=()
	for dir in "${BOARD_LIBS[@]}"; do
		[[ -d "$dir" ]] && existing+=("$dir")
	done
	(( ${#existing[@]} > 0 )) || die "no H7 libs under build/scons/libs; build with COVERAGE=1 h7-rtos first"
	shopt -s nullglob
	gcda=()
	for dir in "${existing[@]}"; do
		gcda+=("$dir"/*.gcda "$dir"/*/*.gcda "$dir"/*/*/*.gcda)
	done
	shopt -u nullglob
	#nullglob leaves literal patterns out; drop any that are still globs
	real=()
	for f in "${gcda[@]}"; do
		[[ -f "$f" ]] && real+=("$f")
	done
	(( ${#real[@]} > 0 )) || die "no board .gcda under app/h7 services/h7 bsp/h7 os/rtos; load a COVERAGE=1 image, exercise it, then shell: coverage"
	out="$ROOT/build/coverage/board"
	rm -rf "$out"
	gcovr_report "$out" --gcov-executable "$ARM_GCOV" "${existing[@]}"
	exit 0
fi

#pc: host unit tests (same sources as kernel/driver/shell suites) + instrumented pc smoke
CFLAGS=(-Wall -Wextra -Werror)
COV_CFLAGS=("${CFLAGS[@]}" --coverage -fprofile-abs-path)
cov=build/coverage
rm -rf "$cov"
mkdir -p "$cov/unit" "$cov/report"

gcc "${COV_CFLAGS[@]}" -Isrc/os/kernel/include -Isrc/os/include \
	test/test_kernel_timeout.c -o "$cov/unit/kernel_timeout" &&
"$cov/unit/kernel_timeout" &&
gcc "${COV_CFLAGS[@]}" -Isrc/os/kernel/include -Isrc/os/include \
	test/test_notification.c src/os/kernel/notification.c -o "$cov/unit/notification" &&
"$cov/unit/notification" &&
gcc "${COV_CFLAGS[@]}" -Isrc/os/rtos/include \
	test/test_timeout_list.c -o "$cov/unit/timeout_list" &&
"$cov/unit/timeout_list" &&
gcc "${COV_CFLAGS[@]}" -Isrc/services/include \
	test/test_driver.c src/services/driver.c -o "$cov/unit/driver" &&
"$cov/unit/driver" &&
gcc "${COV_CFLAGS[@]}" -Isrc/app/include -Isrc/services/include -Isrc/bsp/include -Isrc/os/include \
	test/test_shell.c src/app/shell.c -o "$cov/unit/shell" &&
"$cov/unit/shell" || exit 1

./build.sh COVERAGE=1 pc || exit 1
#Stale host .gcda from earlier COVERAGE=1 runs would merge into this report
find build/scons -path '*/pc/*' -name '*.gcda' -delete 2>/dev/null || true
find build/scons/libs/os/pthread -name '*.gcda' -delete 2>/dev/null || true
bash test/smoke_pc.sh || exit 1
#Host gcov only — do not scan H7 trees (ARM .gcno/.gcda → version mismatch / wrong gcov).
PC_LIBS=(
	"$cov/unit"
	build/scons/libs/app/pc
	build/scons/libs/services/pc
	build/scons/libs/bsp/pc
	build/scons/libs/os/pthread
)
gcovr_report "$cov/report" "${PC_LIBS[@]}"
