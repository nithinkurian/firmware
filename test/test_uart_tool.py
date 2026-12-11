#!/usr/bin/env python3
"""Tests scripts/uart.py without a board: a pseudo-terminal stands in for the ST-LINK port."""

import os
import pty
import select
import subprocess
import sys
import time
import tty
import unittest

TOOL = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'scripts', 'uart.py')

BOOT = [
	'\x1b[0m00:00:00.000 I boot   : h7 CustomRTOS build=09174b55 git=fb61fd8 (Dec 11 2026 00:15)\x1b[0m\r',
	'00:00:00.000 I boot   : reset cause: NRST pin (reset button or ST-LINK)\r',
	'00:00:10.008 I timer  : sending "Welcome to queue" (16 bytes)\r',
	'00:00:10.014 I rx     : got "Welcome to queue" (16 bytes)\r',
]
FAULT = [
	'\x1b[1;31m00:00:00.004 E fault  : UsageFault CFSR=0x02000000 HFSR=0x00000000\x1b[0m\r',
	'00:00:00.004 E fault  :   DIVBYZERO: integer divide by zero with CCR.DIV_0_TRP set\r',
]


def run_tool(lines, *args, delay=0.3):
	"""Starts the tool on the pty slave, writes lines to the master, returns (exit code, stdout)."""
	master, slave = pty.openpty()
	slave_path = os.ttyname(slave)
	tool = subprocess.Popen([sys.executable, TOOL, '--port', slave_path, '--no-log', *args],
							stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
	time.sleep(delay)	#let it open and flush the port
	for line in lines:
		os.write(master, (line + '\n').encode())
		time.sleep(0.02)
	try:
		output, _ = tool.communicate(timeout=15)
	finally:
		os.close(master)
		os.close(slave)
	return tool.returncode, output


class UartToolTest(unittest.TestCase):
	def test_expect_in_order_passes(self):
		code, output = run_tool(BOOT, '--expect', r'boot .*build=', '--expect', r'rx +: got')
		self.assertEqual(code, 0, output)
		self.assertIn('PASS', output)

	def test_missing_expect_times_out(self):
		code, output = run_tool(BOOT, '--expect', 'never printed', '--timeout', '1.5')
		self.assertEqual(code, 1, output)
		self.assertIn('TIMEOUT', output)

	def test_error_line_fails(self):
		code, output = run_tool(BOOT[:2] + FAULT, '--expect', r'rx +: got', '--timeout', '5')
		self.assertEqual(code, 2, output)
		self.assertIn('FAIL on line', output)

	def test_allow_errors_for_fault_demos(self):
		code, output = run_tool(BOOT[:2] + FAULT, '--expect', 'UsageFault', '--expect', 'DIVBYZERO',
								'--allow-errors', '--timeout', '5')
		self.assertEqual(code, 0, output)

	def test_fail_pattern(self):
		code, output = run_tool(BOOT, '--expect', r'rx +: got', '--fail', 'sending')
		self.assertEqual(code, 2, output)

	def test_high_baud_rate_accepted(self):
		code, output = run_tool(BOOT, '--baud', '4000000', '--expect', r'rx +: got')
		self.assertEqual(code, 0, output)
		self.assertIn('at 4000000', output)

	def test_send_reaches_port(self):
		master, slave = pty.openpty()
		tty.setraw(master)
		tool = subprocess.Popen([sys.executable, TOOL, '--port', os.ttyname(slave), '--no-log',
								 '--send', r'hello\r\n', '--send', r'\x01', '--timeout', '1', '--expect', 'never'],
								stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
		received = b''
		deadline = time.time() + 5
		while len(received) < 8 and time.time() < deadline:
			if select.select([master], [], [], 0.1)[0]:
				received += os.read(master, 100)
		tool.communicate(timeout=15)
		os.close(master)
		os.close(slave)
		self.assertEqual(received, b'hello\r\n\x01')	#exactly what was asked for, escapes decoded

	def test_stdin_goes_to_port(self):
		master, slave = pty.openpty()
		tty.setraw(master)
		tool = subprocess.Popen([sys.executable, TOOL, '--port', os.ttyname(slave), '--no-log', '--timeout', '2',
								 '--expect', 'never'], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
								stderr=subprocess.STDOUT)
		time.sleep(0.5)
		tool.stdin.write(b'typed\r')	#as given: a CR stays a CR
		tool.stdin.flush()
		received = b''
		deadline = time.time() + 5
		while len(received) < 6 and time.time() < deadline:
			if select.select([master], [], [], 0.1)[0]:
				received += os.read(master, 100)
		tool.stdin.close()
		tool.wait(timeout=15)
		tool.stdout.close()
		os.close(master)
		os.close(slave)
		self.assertEqual(received, b'typed\r')

	def test_send_needs_a_port(self):
		result = subprocess.run([sys.executable, TOOL, '--port', '-', '--send', 'x'], input='', capture_output=True, text=True)
		self.assertEqual(result.returncode, 3, result.stderr)

	def test_colours_stripped_on_request(self):
		code, output = run_tool(BOOT, '--expect', r'boot', '--no-colour')
		self.assertEqual(code, 0, output)
		self.assertNotIn('\x1b[', output)


if __name__ == '__main__':
	unittest.main(verbosity=2)
