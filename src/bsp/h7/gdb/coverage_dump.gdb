# Dump gcov .gcda from a running COVERAGE=1 image.
# libgcov fills an in-RAM bundle (OpenOCD-native SYS_OPEN cannot use RAM pathnames; GDB
# fileio can but is ~seconds per file). One `dump binary memory` pulls the bundle.
# Host: scripts/gcov_staging.sh unpacks bundle.bin into .gcda under /tmp/firmware_gcda.
# Used by: ./build.sh coverage dump <target>
#
# Docs: docs/guides/coverage.md
set pagination off
target remote localhost:3333
shell mkdir -p /tmp/firmware_gcda
monitor halt
printf "coverage dump: firmware_gcov_dump() → RAM bundle, then GDB dump memory...\n"
call (void)firmware_gcov_dump()
printf "coverage dump: bundle %u files, %u bytes\n", gcov_bundle_files, gcov_bundle_len
dump binary memory /tmp/firmware_gcda/bundle.bin gcov_bundle (gcov_bundle + gcov_bundle_len)
monitor resume
detach
quit
