#!/usr/bin/env bash
#The tests that need no board, by suite: ./build.sh test [suite...] (no suite = all of them).
#Each suite runs on its own; a failing one doesn't stop the others. Exit code 0 when all passed,
#1 when any failed, 2 for an unknown suite. --list prints the suite names (the GUI reads them).
#
#  lint      bash -n and shellcheck of build.sh, run.sh and the test scripts
#  uart      scripts/uart.py on a pseudo-terminal
#  swo       scripts/swo.py decoder
#  consoles  ./build.sh semi/swo with a fake openocd
#  kernel    kernel timeouts and the timeout list (tick wrap-around), task notifications
#  driver    driver lifecycle (services/driver.c)
#  shell     console shell commands (app/shell.c) with everything below it stubbed
#  smoke     builds the pc target and checks its output with the UART tool
#  gui       the web GUI's server API (builds and runs the pc target through it)
#  coverage  gcov on unit tests + COVERAGE=1 pc smoke; gcovr report in build/coverage/ (not in "all")
#
#Docs: docs/guides/gui.md "Tests"; docs/guides/coverage.md; .github/workflows/ci.yml runs the same checks.

#The suite_* functions are called by name ("suite_$name"), which shellcheck can't see
# shellcheck disable=SC2329
set -u

cd "$(dirname "$0")/.." || exit 2
SUITES=(lint uart swo consoles kernel driver shell smoke gui coverage)
CFLAGS=(-Wall -Wextra -Werror)
COV_CFLAGS=("${CFLAGS[@]}" --coverage -fprofile-abs-path)
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

suite_lint() {
	bash test/lint_scripts.sh || return 1
	if command -v shellcheck >/dev/null 2>&1; then
		shellcheck test/lint_scripts.sh test/smoke_pc.sh test/run_tests.sh
	fi
}
suite_uart()     { python3 test/test_uart_tool.py; }
suite_swo()      { python3 test/test_swo_tool.py; }
suite_consoles() { python3 test/test_consoles.py; }
suite_kernel() {
	gcc "${CFLAGS[@]}" -Isrc/os/kernel/include -Isrc/os/include test/test_kernel_timeout.c -o "$TMP/kernel_timeout" &&
	"$TMP/kernel_timeout" &&
	gcc "${CFLAGS[@]}" -Isrc/os/kernel/include -Isrc/os/include test/test_notification.c src/os/kernel/notification.c -o "$TMP/notification" &&
	"$TMP/notification" &&
	gcc "${CFLAGS[@]}" -Isrc/os/rtos/include test/test_timeout_list.c -o "$TMP/timeout_list" &&
	"$TMP/timeout_list"
}
suite_driver() {
	gcc "${CFLAGS[@]}" -Isrc/services/include test/test_driver.c src/services/driver.c -o "$TMP/driver" &&
	"$TMP/driver"
}
suite_shell() {
	gcc "${CFLAGS[@]}" -Isrc/app/include -Isrc/services/include -Isrc/bsp/include -Isrc/os/include \
		test/test_shell.c src/app/shell.c -o "$TMP/shell" &&
	"$TMP/shell"
}
suite_smoke()    { ./build.sh pc && bash test/smoke_pc.sh; }
suite_gui()      { python3 test/test_gui_server.py; }
suite_coverage() {
	#Not part of "all": needs gcovr and a second pc build. Docs: docs/guides/coverage.md
	if ! command -v gcovr >/dev/null 2>&1; then
		echo "coverage: install gcovr (e.g. pip install --user gcovr)" >&2
		return 1
	fi
	local cov=build/coverage
	rm -rf "$cov"
	mkdir -p "$cov/unit" "$cov/report"
	#Host unit tests (same sources as kernel/driver/shell suites)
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
	"$cov/unit/shell" || return 1
	#Full PC image under gcov, exercised by the smoke script
	./build.sh COVERAGE=1 pc || return 1
	bash test/smoke_pc.sh || return 1
	#Report only our sources (not FreeRTOS tree, tools, or the test harnesses)
	gcovr --root . \
		--filter 'src/' \
		--exclude 'src/os/free/' \
		--exclude 'test/' \
		--txt "$cov/report/summary.txt" \
		--html-details "$cov/report/index.html" \
		"$cov/unit" build/scons || return 1
	echo "coverage: HTML $cov/report/index.html"
	cat "$cov/report/summary.txt"
}

if [[ "${1:-}" == "--list" ]]; then
	printf '%s\n' "${SUITES[@]}"
	exit 0
fi

selected=("$@")
if [[ ${#selected[@]} -eq 0 || "${selected[0]}" == "all" ]]; then
	#Default "all" skips coverage (slower, needs gcovr); run it with: ./build.sh test coverage
	selected=()
	for name in "${SUITES[@]}"; do
		[[ "$name" == coverage ]] || selected+=("$name")
	done
fi
for name in "${selected[@]}"; do
	if [[ ! " ${SUITES[*]} " == *" $name "* ]]; then
		echo "unknown test suite: $name (one of: all ${SUITES[*]})"
		exit 2
	fi
done

failed=()
for name in "${selected[@]}"; do
	echo "=== test $name"
	start=$SECONDS
	if "suite_$name"; then
		echo "=== PASS $name ($((SECONDS - start)) s)"
	else
		echo "=== FAIL $name ($((SECONDS - start)) s)"
		failed+=("$name")
	fi
done

echo
if [[ ${#failed[@]} -eq 0 ]]; then
	echo "tests: all ${#selected[@]} suite(s) passed: ${selected[*]}"
	exit 0
fi
echo "tests: ${#failed[@]} of ${#selected[@]} suite(s) failed: ${failed[*]}"
exit 1
