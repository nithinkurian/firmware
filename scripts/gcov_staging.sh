#!/usr/bin/env bash
# Host-side staging for on-target gcov dumps.
# Firmware sets GCOV_PREFIX=/tmp/firmware_gcda and GCOV_PREFIX_STRIP so libgcov
# uses short paths like libs/os/rtos/foo.gcda inside an in-RAM bundle. GDB writes
# /tmp/firmware_gcda/bundle.bin; this script unpacks it and moves .gcda next to .gcno.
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
	echo "coverage-dump: staged ${n} dirs under ${GCOV_STAGING} (relative to ${BUILD_DIR})"
}

# Unpack GDB bundle.bin (magic GCOV) into staging .gcda files.
unpack_bundle() {
	local bundle="${GCOV_STAGING}/bundle.bin"
	[[ -f "$bundle" ]] || return 0
	python3 - "$bundle" "${GCOV_STAGING}" <<'PY'
import os, struct, sys

path, dest = sys.argv[1], sys.argv[2]
data = open(path, "rb").read()
if len(data) < 12 or data[:4] != b"GCOV":
	sys.stderr.write("coverage-dump: bad bundle magic in %s\n" % path)
	sys.exit(1)
ver, nfiles = struct.unpack_from("<II", data, 4)
if ver != 1:
	sys.stderr.write("coverage-dump: unsupported bundle version %u\n" % ver)
	sys.exit(1)
off = 12
for _ in range(nfiles):
	if off + 2 > len(data):
		sys.stderr.write("coverage-dump: truncated bundle (path_len)\n")
		sys.exit(1)
	(plen,) = struct.unpack_from("<H", data, off)
	off += 2
	if off + plen + 4 > len(data):
		sys.stderr.write("coverage-dump: truncated bundle (path/data_len)\n")
		sys.exit(1)
	rel = data[off : off + plen].decode("utf-8", errors="replace")
	off += plen
	(dlen,) = struct.unpack_from("<I", data, off)
	off += 4
	if off + dlen > len(data):
		sys.stderr.write("coverage-dump: truncated bundle (data)\n")
		sys.exit(1)
	payload = data[off : off + dlen]
	off += dlen
	if not rel or rel.startswith("/") or ".." in rel.split("/"):
		sys.stderr.write("coverage-dump: refusing path %r\n" % rel)
		sys.exit(1)
	out = os.path.join(dest, rel)
	os.makedirs(os.path.dirname(out), exist_ok=True)
	with open(out, "wb") as f:
		f.write(payload)
print("coverage-dump: unpacked %u .gcda from bundle (%u bytes)" % (nfiles, len(data)))
PY
}

relocate() {
	local f rel dest n=0
	[[ -d "${GCOV_STAGING}" ]] || {
		echo "coverage-dump: no staging dir ${GCOV_STAGING}"
		return 0
	}
	unpack_bundle
	while IFS= read -r -d '' f; do
		case "$(basename "$f")" in
			_*) continue ;;	# probes
			bundle.bin) continue ;;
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
