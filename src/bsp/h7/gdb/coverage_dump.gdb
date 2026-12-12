# Dump gcov .gcda from a running COVERAGE=1 image.
# OpenOCD-native SYS_OPEN only reliably reads pathnames from flash; libgcov uses RAM
# (GCOV_PREFIX + heap). With GDB attached, fileio routes File-I/O through GDB so RAM
# paths work. Do not leave fileio on without GDB (SYS_OPEN hangs). Staging under
# GCOV_PREFIX=/tmp/firmware_gcda.
# Used by: ./build.sh coverage dump <target>
#
# Docs: docs/guides/coverage.md
set pagination off
target remote localhost:3333
monitor arm semihosting enable
monitor arm semihosting_fileio enable
shell mkdir -p /tmp/firmware_gcda
monitor halt
printf "coverage dump: firmware_gcov_dump() via GDB semihosting fileio...\n"
call (void)firmware_gcov_dump()
monitor arm semihosting_fileio disable
monitor resume
detach
quit
