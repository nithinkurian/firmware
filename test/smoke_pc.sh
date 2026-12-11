#!/usr/bin/env bash
#Runs the pc build and checks its output with the UART tool, the same checks a board run gets:
#boot banner, a message through the queue, the semaphore blinks and the status line, and a
#line typed on stdin (the console UART's receive side) coming back from the console task.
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
#stdin: one line after 2 s, then end of input (read gets 0 bytes from then on)
{ sleep 2; printf 'hello board\n'; } | timeout 40 "$firmware" | python3 scripts/uart.py --port - --no-log --no-colour --timeout 30 \
	--expect 'boot +: pc pthread build=' \
	--expect 'boot +: starting the scheduler' \
	--expect 'swtmr +: timer manager running' \
	--expect 'console +: got "hello board" \(11 bytes\)' \
	--expect 'stack +: not measured on pthread' \
	--expect 'rx +: got "Welcome to queue"' \
	--expect 'notify +: DATA_RECEIVED' \
	--expect 'notify +: LED_BLINK_OFF' \
	--expect 'status +: messages sent=2 received=[12]\b' \
	--expect 'rx +: got "Welcome to queue"'
