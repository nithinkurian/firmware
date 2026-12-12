#!/usr/bin/env bash
# Host-side staging for on-target gcov dumps.
# Firmware sets GCOV_PREFIX=/tmp/firmware_gcda and GCOV_PREFIX_STRIP so libgcov
# writes short paths like /tmp/firmware_gcda/libs/os/rtos/foo.gcda (OpenOCD often
# cannot create under $HOME, and long /tmp/.../home/sera/... paths also Skip).
#
# Usage:
#   scripts/gcov_staging.sh prepare [build_dir]
#   scripts/gcov_staging.sh relocate [build_dir]
# Docs: docs/guides/coverage.md

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
cmd="${1:-}"
if [[ "$cmd" != "prepare" && "$cmd" != "relocate" ]]; then
	echo "usage: $0 prepare|relocate [build_dir]" >&2
	exit 2
fi
BUILD_DIR="${2:-${BUILD_DIR:-${REPO_ROOT}/build/scons}}"
BUILD_DIR="$(cd "${BUILD_DIR}" && pwd)"
GCOV_STAGING="${GCOV_STAGING:-/tmp/firmware_gcda}"

board_gcno_roots() {
	printf '%s\n' \
		"${BUILD_DIR}/libs/app/h7" \
		"${BUILD_DIR}/libs/services/h7" \
		"${BUILD_DIR}/libs/bsp/h7" \
		"${BUILD_DIR}/libs/os/rtos" \
		"${BUILD_DIR}/h7-rtos/bsp/h7/startup" \
		"${BUILD_DIR}/h7-free/bsp/h7/startup"
}

# Path relative to BUILD_DIR (matches GCOV_PREFIX_STRIP of abs(build/scons) components).
rel_to_build() {
	local abs="$1"
	echo "${abs#"${BUILD_DIR}"/}"
}

prepare() {
	local gcno rel dest_dir n=0 root
	rm -rf "${GCOV_STAGING}"
	mkdir -p "${GCOV_STAGING}"
	while IFS= read -r root; do
		[[ -d "$root" ]] || continue
		while IFS= read -r -d '' gcno; do
			rel="$(rel_to_build "$(cd "$(dirname "$gcno")" && pwd)")"
			dest_dir="${GCOV_STAGING}/${rel}"
			mkdir -p "$dest_dir"
			n=$((n + 1))
		done < <(find "$root" -name '*.gcno' -print0 2>/dev/null)
	done < <(board_gcno_roots)
	: >"${GCOV_STAGING}/_semihost_probe.gcda" || true
	# Nested probe used after strip (see gcov_semihost_probe)
	mkdir -p "${GCOV_STAGING}/libs/os/rtos"
	: >"${GCOV_STAGING}/libs/os/rtos/_semihost_probe.gcda" || true
	echo "coverage-dump: staged ${n} dirs under ${GCOV_STAGING} (relative to ${BUILD_DIR})"
}

relocate() {
	local f rel dest n=0
	[[ -d "${GCOV_STAGING}" ]] || {
		echo "coverage-dump: no staging dir ${GCOV_STAGING}"
		return 0
	}
	while IFS= read -r -d '' f; do
		case "$(basename "$f")" in
			_*) continue ;;	# probes: _semihost_probe, _fopen_probe, …
		esac
		rel="${f#"${GCOV_STAGING}"/}"
		[[ "$rel" == /* ]] && continue	# unexpected abs leftover
		[[ "$rel" == "$f" ]] && continue
		dest="${BUILD_DIR}/${rel}"
		mkdir -p "$(dirname "$dest")"
		mv -f "$f" "$dest"
		n=$((n + 1))
	done < <(find "${GCOV_STAGING}" -name '*.gcda' -print0 2>/dev/null)
	echo "coverage-dump: relocated ${n} .gcda into ${BUILD_DIR}"
}

case "$cmd" in
	prepare) prepare ;;
	relocate) relocate ;;
esac
