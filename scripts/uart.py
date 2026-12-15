#!/usr/bin/env python3
r"""Serial console for the board: show, log, check and decode the firmware output.

  ./build.sh uart                                   monitor the ST-LINK port, log to build/logs/
  ./build.sh uart --expect 'boot .*build=' --expect 'rx +: got'
                                                    exit 0 once every pattern was seen (in order)
  ./build.sh uart --decode h7-rtos                  decode fault dumps as soon as they arrive
  ./build.sh uart --send 'tasks\n' --expect 'shell +: console +2 +running'
                                                    send bytes to the board, then check the reply
  ./build.sh semi h7-rtos [options]                 the same for semihosting or SWO output (run.sh
  ./build.sh swo h7-rtos [options]                  pipes OpenOCD, or OpenOCD + swo.py, into --port -)

Linux only, no dependencies (termios instead of pyserial). Close gtkterm/screen first: two
programs reading one port each get only part of the bytes.

Input: whatever arrives on stdin goes to the board unchanged. In a terminal that is each line
typed, after Enter, ending in '\n' as the terminal gives it; from the GUI, the text of its input
box with the line ending chosen there. Nothing is added or translated. --send TEXT sends bytes
from the command line, with \n, \r, \t and \xNN escapes. With --port - stdin is the output to
show, so nothing is sent.

Exit codes: 0 ok (or Ctrl-C while monitoring), 1 timeout before all --expect matched,
2 a --fail pattern (or an error line) was seen, 3 port problem.
"""

import argparse
import codecs
import datetime
import glob
import json
import os
import re
import select
import subprocess
import sys
import tempfile
import termios
import time
import tty

REPO_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ANSI = re.compile(r'\x1b\[[0-9;]*m')
#log.c line layout: "HH:MM:SS.mmm <level> <tag> : message"
ERROR_LINE = re.compile(r'^\S+ E \S+ +: ')
FAULT_LINE = re.compile(r'^\S+ E fault +: ')
FAULT_QUIET_S = 0.5		#a dump is complete when no fault line came for this long
#The termios speeds Linux has, up to 4 Mbit/s (the firmware's limit with oversampling by 16).
#Whether the USB serial bridge (the ST-LINK) keeps up at the high ones is the bridge's business.
BAUD = {rate: getattr(termios, 'B%d' % rate) for rate in (9600, 19200, 38400, 57600, 115200, 230400,
		460800, 500000, 576000, 921600, 1000000, 1152000, 1500000, 2000000, 2500000, 3000000, 3500000,
		4000000) if hasattr(termios, 'B%d' % rate)}
STLINK_MAX_BAUD = 2000000	#highest rate seen working through the MB1137's ST-LINK/V2-1

EXIT_OK, EXIT_TIMEOUT, EXIT_FAIL, EXIT_PORT = 0, 1, 2, 3


def port_error(message):
	print('uart: ' + message, file=sys.stderr)
	sys.exit(EXIT_PORT)


def classify_serial_name(name):
	"""kind for a by-id basename or tty node: stlink | cdc | other (CDC vs ST-LINK VCP)."""
	n = name.lower()
	#ST-LINK VCP (0483:374b) — match before generic "stm"
	if re.search(r'st-?link|stm32.?stlink|0483_374', n):
		return 'stlink'
	#TinyUSB CDC (cafe:4001, product Nucleo-H743 CDC)
	if re.search(r'cafe|nucleo-h743|firmware_nucleo|4001', n):
		return 'cdc'
	if 'cdc' in n:
		return 'cdc'
	return 'other'


def list_ports():
	"""Serial devices for console: [{path, label, kind, device}]. Prefer /dev/serial/by-id."""
	seen = {}	#realpath → entry (dedupe by-id vs ttyACM*)
	entries = []

	def add(path, kind, label):
		try:
			real = os.path.realpath(path)
		except OSError:
			real = path
		if real in seen:
			return
		entry = {'path': path, 'label': label, 'kind': kind, 'device': real}
		seen[real] = entry
		entries.append(entry)

	for path in sorted(glob.glob('/dev/serial/by-id/*')):
		base = os.path.basename(path)
		kind = classify_serial_name(base)
		try:
			dev = os.path.basename(os.path.realpath(path))
		except OSError:
			dev = base
		if kind == 'stlink':
			label = f'ST-LINK VCP ({dev})'
		elif kind == 'cdc':
			label = f'MCU CDC ({dev})'
		else:
			label = f'{base} ({dev})'
		add(path, kind, label)

	for path in sorted(glob.glob('/dev/ttyACM*') + glob.glob('/dev/ttyUSB*')):
		add(path, 'other', os.path.basename(path))

	order = {'cdc': 0, 'stlink': 1, 'other': 2}
	entries.sort(key=lambda e: (order.get(e['kind'], 9), e['path']))
	return entries


def find_port():
	"""ST-LINK VCP: by-id if present, else first ttyACM. Use list_ports() / --port for CDC."""
	ports = list_ports()
	for entry in ports:
		if entry['kind'] == 'stlink':
			return entry['path']
	for entry in ports:
		if entry['device'].startswith('/dev/ttyACM') or entry['path'].startswith('/dev/ttyACM'):
			return entry['path']
	port_error('No serial port found (no /dev/serial/by-id/*STLink*, no /dev/ttyACM*). '
			   'Is the board connected? Use --port to choose one.')


def open_port(path, baud):
	if path == '-':
		return sys.stdin.fileno()
	real = os.path.realpath(path)
	lock = '/var/lock/LCK..' + os.path.basename(real)
	if os.path.exists(lock):
		print(f'warning: {lock} exists, another program (gtkterm?) may have the port open', file=sys.stderr)
	try:
		fd = os.open(path, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
	except PermissionError:
		port_error(f'Permission denied on {path}: add yourself to the dialout group '
				   f'(sudo usermod -aG dialout $USER, then log in again)')
	except OSError as error:
		port_error(f'Cannot open {path}: {error.strerror}')
	tty.setraw(fd)
	attrs = termios.tcgetattr(fd)
	attrs[4] = attrs[5] = BAUD[baud]		#ispeed, ospeed
	attrs[2] |= termios.CLOCAL | termios.CREAD
	termios.tcsetattr(fd, termios.TCSANOW, attrs)
	termios.tcflush(fd, termios.TCIFLUSH)	#drop bytes received before we started
	return fd


class FaultDecoder:
	"""Collects consecutive fault lines and runs './run.sh decode <target>' once the dump ends."""

	def __init__(self, target):
		self.target = target
		self.lines = []
		self.last = 0.0

	def add(self, clean_line):
		if self.target and FAULT_LINE.match(clean_line):
			self.lines.append(clean_line)
			self.last = time.monotonic()

	def poll(self, out):
		if self.lines and time.monotonic() - self.last > FAULT_QUIET_S:
			with tempfile.NamedTemporaryFile('w', suffix='.log', delete=False) as dump:
				dump.write('\n'.join(self.lines) + '\n')
			self.lines = []
			result = subprocess.run(['bash', os.path.join(REPO_ROOT, 'run.sh'), 'decode', self.target, dump.name],
									capture_output=True, text=True, cwd=REPO_ROOT)
			os.unlink(dump.name)
			out('---- decode ' + self.target + ' ' + '-' * 40)
			for line in (result.stdout + result.stderr).splitlines():
				out(line)
			out('-' * 60)


def built_baud(target):
	"""BAUD= the target was built with (build/scons/<target>/build_info.txt), or None."""
	if not target:
		return None
	try:
		with open(os.path.join(REPO_ROOT, 'build', 'scons', target, 'build_info.txt')) as info:
			for line in info:
				if line.startswith('BAUD='):
					baud = int(line[len('BAUD='):])
					return baud if baud in BAUD else None
	except (OSError, ValueError):
		pass
	return None


def main():
	parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
	parser.add_argument('--port', help="serial device (default: ST-LINK auto-detect), '-' reads stdin")
	parser.add_argument('--baud', type=int, choices=sorted(BAUD),
						help='default: BAUD= of the --decode target (build_info.txt), else 115200')
	parser.add_argument('--log', help='log file (default: build/logs/uart_<date>_<time>.log)')
	parser.add_argument('--no-log', action='store_true', help='do not write a log file')
	parser.add_argument('--log-prefix', default='uart', help='start of the default log file name (semi uses semi)')
	parser.add_argument('--expect', action='append', default=[], metavar='REGEX',
						help='pattern that must appear, in the given order; repeatable')
	parser.add_argument('--fail', action='append', default=[], metavar='REGEX',
						help='pattern that fails the run immediately; repeatable')
	parser.add_argument('--allow-errors', action='store_true',
						help="with --expect, don't fail on 'E' log lines (fault demos)")
	parser.add_argument('--timeout', type=float, help='seconds to wait for --expect (default 30)')
	parser.add_argument('--decode', metavar='TARGET', help='decode fault dumps with this build (e.g. h7-rtos)')
	parser.add_argument('--host-time', action='store_true', help='prefix screen lines with the PC time')
	parser.add_argument('--no-colour', action='store_true', help='strip ANSI colours on screen')
	parser.add_argument('--send', action='append', default=[], metavar='TEXT',
						help=r'bytes to send once the port is open, with \n \r \t \xNN escapes; repeatable')
	parser.add_argument('--list-ports', action='store_true',
						help='print ST-LINK/CDC serial ports as JSON and exit')
	args = parser.parse_args()

	if args.list_ports:
		print(json.dumps({'ports': list_ports()}))
		sys.exit(EXIT_OK)

	expects = [re.compile(p) for p in args.expect]
	fails = [re.compile(p) for p in args.fail]
	if expects and not args.allow_errors:
		fails.append(ERROR_LINE)
	timeout = args.timeout if args.timeout is not None else (30.0 if expects else None)
	if args.baud is None:
		args.baud = built_baud(args.decode) or 115200

	port = args.port or find_port()
	if args.send and port == '-':
		port_error("--send needs a serial port, not '-' (stdin)")
	fd = open_port(port, args.baud)

	log_file = None
	if not args.no_log:
		path = args.log or os.path.join(REPO_ROOT, 'build', 'logs',
										datetime.datetime.now().strftime(args.log_prefix + '_%Y%m%d_%H%M%S.log'))
		os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
		log_file = open(path, 'w', buffering=1)

	print(f'uart: {port} at {args.baud}' + (f', log {log_file.name}' if log_file else '') +
		  (f', waiting up to {timeout:g}s for {len(expects)} pattern(s)' if expects else ', Ctrl-C to stop'),
		  file=sys.stderr)
	if args.baud > STLINK_MAX_BAUD and port != '-':
		print(f'uart: warning: {args.baud} is above the {STLINK_MAX_BAUD} the ST-LINK/V2-1 virtual COM port '
			  'is known to carry; expect nothing or garbage through it', file=sys.stderr)
	if port != '-':
		print('uart: press the board reset button (black, B2) to see the boot lines', file=sys.stderr)

	def out(text, clean=None):
		clean = ANSI.sub('', text) if clean is None else clean
		stamp = datetime.datetime.now().strftime('%H:%M:%S.%f')[:-3]
		screen = clean if args.no_colour else text
		sys.stdout.write((f'[{stamp}] ' if args.host_time else '') + screen + '\n')
		sys.stdout.flush()
		if log_file:
			log_file.write(f'[{stamp}] {clean}\n')

	for text in args.send:
		os.write(fd, codecs.decode(text, 'unicode_escape').encode('latin-1'))
	#stdin goes to the board unchanged (not with --port -: there stdin is the output to show)
	keyboard = None
	if port != '-':
		try:
			keyboard = sys.stdin.fileno()
		except (AttributeError, ValueError, OSError):
			keyboard = None

	decoder = FaultDecoder(args.decode)
	start = time.monotonic()
	pending = b''
	next_expect = 0
	exit_code = EXIT_OK
	try:
		while True:
			if timeout is not None and time.monotonic() - start > timeout:
				missing = ', '.join(p.pattern for p in expects[next_expect:])
				print(f'uart: TIMEOUT after {timeout:g}s, not seen: {missing}', file=sys.stderr)
				exit_code = EXIT_TIMEOUT
				break
			ready, _, _ = select.select([fd] + ([keyboard] if keyboard is not None else []), [], [], 0.1)
			decoder.poll(out)
			if keyboard in ready:
				typed = os.read(keyboard, 1024)
				if typed:
					os.write(fd, typed)
				else:
					keyboard = None		#end of stdin (Ctrl-D, /dev/null): keep showing output
			if fd not in ready:
				continue
			try:
				data = os.read(fd, 4096)
			except BlockingIOError:
				continue
			except OSError as error:
				print(f'uart: port error: {error.strerror} (board unplugged?)', file=sys.stderr)
				exit_code = EXIT_PORT
				break
			if not data:
				if port == '-':
					break		#end of stdin
				continue
			pending += data
			*lines, pending = pending.split(b'\n')
			for raw in lines:
				text = raw.decode('utf-8', errors='replace').rstrip('\r')
				clean = ANSI.sub('', text)
				out(text, clean)
				decoder.add(clean)
				if next_expect < len(expects) and expects[next_expect].search(clean):
					next_expect += 1
					continue	#an expected line is never a failure
				if any(p.search(clean) for p in fails):
					print(f'uart: FAIL on line: {clean}', file=sys.stderr)
					exit_code = EXIT_FAIL
			if exit_code == EXIT_FAIL:
				time.sleep(FAULT_QUIET_S + 0.1)		#let a fault dump finish and get decoded
				drain_and_decode(fd, decoder, out)
				break
			if expects and next_expect == len(expects):
				print(f'uart: PASS, all {len(expects)} pattern(s) seen', file=sys.stderr)
				break
	except KeyboardInterrupt:
		pass
	finally:
		if decoder.lines:	#dump cut short by Ctrl-C, timeout or end of input
			decoder.last = 0.0
			decoder.poll(out)
		if log_file:
			log_file.close()
	return exit_code


def drain_and_decode(fd, decoder, out):
	"""After a failure: show whatever is still buffered, then decode a pending fault dump."""
	pending = b''
	while select.select([fd], [], [], 0.05)[0]:
		try:
			data = os.read(fd, 4096)
		except OSError:
			break
		if not data:
			break
		pending += data
	for raw in pending.split(b'\n'):
		text = raw.decode('utf-8', errors='replace').rstrip('\r')
		if text:
			out(text)
			decoder.add(ANSI.sub('', text))
	if decoder.lines:
		decoder.last = 0.0
		decoder.poll(out)


if __name__ == '__main__':
	sys.exit(main())
