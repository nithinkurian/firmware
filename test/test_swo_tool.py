#!/usr/bin/env python3
"""Tests for scripts/swo.py, the ITM decoder behind './build.sh swo'. No board needed: the
streams are built here the way the ITM sends them.

  python3 test/test_swo_tool.py
"""

import subprocess
import sys
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPO_ROOT / 'scripts'))
from swo import ItmDecoder  # noqa: E402


def port_bytes(text, port=0):
	"""What the firmware's 8-bit writes to a stimulus port look like on the wire."""
	out = bytearray()
	for byte in text:
		out += bytes([(port << 3) | 0x01, byte])
	return bytes(out)


SYNC = bytes(5) + b'\x80'


class ItmDecoderTest(unittest.TestCase):
	def test_port0_text(self):
		self.assertEqual(ItmDecoder().feed(port_bytes(b'boot : hello\r\n')), b'boot : hello\r\n')

	def test_sync_overflow_and_other_ports_dropped(self):
		decoder = ItmDecoder()
		stream = SYNC + port_bytes(b'ab') + port_bytes(b'XX', port=1) + b'\x70' + port_bytes(b'c')
		self.assertEqual(decoder.feed(stream), b'abc')
		self.assertEqual(decoder.overflows, 1)

	def test_wide_writes_and_hardware_packets(self):
		#A 32-bit write to port 0 (size 3 = 4 bytes), a 16-bit one, and a DWT packet (bit 2 set)
		stream = b'\x03ABCD' + b'\x02EF' + b'\x07\x11\x22\x33\x44' + b'\x01G'
		self.assertEqual(ItmDecoder().feed(stream), b'ABCDEFG')

	def test_timestamps_with_continuation(self):
		#Local timestamp: header 0xC0 then bytes with bit 7 set until the last one
		stream = port_bytes(b'x') + b'\xc0\x81\x82\x03' + b'\x10' + port_bytes(b'y')
		self.assertEqual(ItmDecoder().feed(stream), b'xy')

	def test_any_chunk_size(self):
		stream = SYNC + port_bytes(b'split across reads') + b'\x03ABCD'
		decoder = ItmDecoder()
		out = b''.join(decoder.feed(stream[i:i + 1]) for i in range(len(stream)))
		self.assertEqual(out, b'split across readsABCD')

	def test_short_sync_followed_by_data(self):
		#Zeros that end without 0x80 (capture started mid-sync) must not swallow the next packet
		self.assertEqual(ItmDecoder().feed(b'\x00\x00' + port_bytes(b'ok')), b'ok')

	def test_command_line(self):
		stream = SYNC + port_bytes(b'00:00:00.000 I boot   : h7\r\n')
		result = subprocess.run([sys.executable, str(REPO_ROOT / 'scripts' / 'swo.py')],
			input=stream, capture_output=True, timeout=10)
		self.assertEqual(result.returncode, 0, result.stderr)
		self.assertEqual(result.stdout, b'00:00:00.000 I boot   : h7\r\n')


if __name__ == '__main__':
	unittest.main()
