#!/usr/bin/env bash
#Runs the pc build and checks its output with the UART tool, the same checks a board run gets:
#boot banner, a message through the queue, the semaphore blinks and the status line, and shell
#commands typed on stdin (the console UART's receive side) answered by the console task; then a
#second run for the reset command.
#Exit code is the UART tool's: 0 ok, 1 timeout, 2 an error line or --fail pattern.
#Needs ./build.sh pc first, at the default LOG=dbg (swtmr and the notify lines are debug).
set -u

cd "$(dirname "$0")/.." || exit 3
firmware=build/scons/pc/firmware.elf
if [ ! -x "$firmware" ]; then
	echo "$firmware not found, run ./build.sh pc first"
	exit 3
fi

#The firmware never exits by itself: timeout stops it if the checks hang, and it also ends
#(SIGPIPE) as soon as the UART tool has seen everything and closed the pipe
#Only LOG_OUT=uart has the console task (stdin) and so the shell; semi and swo just log
log_out=$(sed -n 's/^LOG_OUT=//p' "$(dirname "$firmware")/build_info.txt" 2>/dev/null)
shell_checks=()
if [ "${log_out:-uart}" = uart ]; then
	shell_checks=(
		--expect 'shell +: > help'
		--expect 'shell +: reset +start over'
		--expect 'shell +: console +2 +running'
		--expect 'shell +: red on'
		--expect 'shell +: errors: overrun=0 framing=0 noise=0 parity=0 dropped=0'
		--expect 'shell +: unknown command "bogus"'
		--expect 'status +: messages sent=0 received=0'
	)
fi

#stdin: shell commands after 2 s, then end of input (read gets 0 bytes from then on)
{ sleep 2; printf 'help\ntasks\nled red on\nerrors\nbogus\nstatus\n'; } | timeout 40 "$firmware" |
python3 scripts/uart.py --port - --no-log --no-colour --timeout 30 \
	--expect 'boot +: pc pthread build=' \
	--expect 'boot +: starting the scheduler' \
	--expect 'swtmr +: timer manager running' \
	"${shell_checks[@]}" \
	--expect 'stack +: not measured on pthread' \
	--expect 'rx +: got "Welcome to queue"' \
	--expect 'notify +: DATA_RECEIVED' \
	--expect 'notify +: LED_BLINK_OFF' \
	--expect 'status +: messages sent=2 received=[12]\b' \
	--expect 'rx +: got "Welcome to queue"' || exit
[ ${#shell_checks[@]} -gt 0 ] || exit 0

#reset: the program executes itself again on the same stdin and stdout, and the new copy says why
{ sleep 1; printf 'reset\n'; sleep 1.5; printf 'tasks\n'; } | timeout 20 "$firmware" |
python3 scripts/uart.py --port - --no-log --no-colour --timeout 15 \
	--expect 'boot +: reset cause: process start' \
	--expect 'shell +: resetting' \
	--expect 'boot +: reset cause: software reset' \
	--expect 'shell +: console +2 +running'
