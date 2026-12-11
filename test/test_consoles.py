#!/usr/bin/env python3
"""Tests for the semi and swo consoles in run.sh, without a board: openocd, ss and GDB are
replaced by small scripts. The fake openocd prints semihosting lines (semi), or writes ITM
packets into the capture FIFO it is given (swo), so the whole chain run.sh sets up is exercised:
openocd -> (swo.py) -> uart.py --expect, flashing in the background, and the LOG_OUT checks.

  python3 test/test_consoles.py
"""

import os
import stat
import subprocess
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[1]
RUN_SH = REPO_ROOT / 'run.sh'

#Prints a listening GDB port only once the fake openocd has started
FAKE_SS = '''#!/bin/sh
[ -f "$FAKE_DIR/listening" ] && echo "LISTEN 0 128 127.0.0.1:3333 0.0.0.0:*"
exit 0
'''

#semi: the log lines appear in openocd's own output. swo: they go into the file given to
#"-output <file>" of the swo capture command, ITM-encoded (one header byte 0x01 per port-0 byte).
FAKE_OPENOCD = '''#!/usr/bin/env python3
import os, sys, time
open(os.path.join(os.environ['FAKE_DIR'], 'listening'), 'w').close()
with open(os.path.join(os.environ['FAKE_DIR'], 'openocd_args'), 'w') as f:
	f.write('\\n'.join(sys.argv[1:]))
lines = [b'00:00:00.000 I boot   : h7 CustomRTOS build=12345678\\r\\n',
	b'00:00:05.014 I rx     : got "Welcome to queue" (16 bytes)\\r\\n']
capture = next((a for a in sys.argv if ' -output ' in a), None)
print('Info : Listening on port 3333 for gdb connections', flush=True)
if capture is None:
	for line in lines:
		sys.stdout.buffer.write(line)
		sys.stdout.flush()
		time.sleep(0.1)
else:
	words = capture.replace(';', ' ').split()
	fifo = words[words.index('-output') + 1]
	with open(fifo, 'wb', buffering=0) as out:
		out.write(bytes(5) + b'\\x80')
		for line in lines:
			out.write(b''.join(bytes([0x01, b]) for b in line))
			time.sleep(0.1)
		time.sleep(5)
time.sleep(30)
'''

FAKE_GDB = '''#!/bin/sh
echo "$@" > "$FAKE_DIR/gdb_args"
exit 0
'''


def write_script(path, text):
	path.write_text(text)
	path.chmod(path.stat().st_mode | stat.S_IXUSR)


class ConsoleTest(unittest.TestCase):
	def setUp(self):
		self.tmp = tempfile.TemporaryDirectory()
		self.dir = Path(self.tmp.name)
		bin_dir = self.dir / 'bin'
		bin_dir.mkdir()
		write_script(bin_dir / 'ss', FAKE_SS)
		write_script(bin_dir / 'openocd', FAKE_OPENOCD)
		write_script(bin_dir / 'gdb', FAKE_GDB)
		self.build = self.dir / 'build'
		self.env = dict(os.environ, FAKE_DIR=str(self.dir), BUILD_DIR=str(self.build),
			ARM_GCC_GDB=str(bin_dir / 'gdb'), PATH=str(bin_dir) + os.pathsep + os.environ['PATH'])

	def tearDown(self):
		self.tmp.cleanup()

	def make_build(self, log_out, clock='pll400'):
		target = self.build / 'h7-rtos'
		target.mkdir(parents=True, exist_ok=True)
		(target / 'firmware.elf').write_bytes(b'\x7fELF')
		(target / 'flash.gdb').write_text('target remote localhost:3333\n')
		(target / 'build_info.txt').write_text('LOG_OUT=%s\nCLOCK=%s\n' % (log_out, clock))

	def run_console(self, kind, *args):
		return subprocess.run(['bash', str(RUN_SH), kind, 'h7-rtos', '--no-log', '--timeout', '15',
			'--expect', 'boot .*build=', '--expect', 'rx +: got', *args],
			env=self.env, capture_output=True, text=True, timeout=60)

	def test_semi_console(self):
		self.make_build('semi')
		result = self.run_console('semi')
		self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
		self.assertIn('PASS', result.stdout + result.stderr)
		self.assertIn('semi: flashed', result.stderr)
		self.assertIn('flash.gdb', (self.dir / 'gdb_args').read_text())

	def test_swo_console_decodes_itm(self):
		self.make_build('swo', clock='hsi')
		result = self.run_console('swo')
		self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
		self.assertIn('PASS', result.stdout + result.stderr)
		self.assertIn('swo: flashed', result.stderr)
		#CLOCK=hsi: the capture is told the trace clock is 64 MHz, the pin 2 MHz
		args = (self.dir / 'openocd_args').read_text()
		self.assertIn('-traceclk 64000000 -pin-freq 2000000', args)
		self.assertIn('-baseaddr 0x5C003000', args)

	def test_wrong_log_out_refused(self):
		self.make_build('uart')
		for kind in ('semi', 'swo'):
			result = self.run_console(kind)
			self.assertNotEqual(result.returncode, 0)
			self.assertIn('built with LOG_OUT=uart', result.stderr)
			self.assertIn('LOG_OUT=' + kind, result.stderr)
		self.assertFalse((self.dir / 'listening').exists(), 'openocd must not start')

	def test_loadsemi_explains_what_replaced_it(self):
		result = subprocess.run(['bash', str(RUN_SH), 'loadsemi', 'h7-rtos'], env=self.env,
			capture_output=True, text=True, timeout=10)
		self.assertNotEqual(result.returncode, 0)
		self.assertIn('LOG_OUT=semi', result.stderr)


if __name__ == '__main__':
	unittest.main()
