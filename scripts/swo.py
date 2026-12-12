#!/usr/bin/env python3
"""Turns the raw SWO stream captured by OpenOCD into the text the firmware wrote to ITM port 0.

The SWO pin carries ITM packets, not plain text: each byte the firmware writes to stimulus
port 0 arrives as a header byte (port number and payload size) and the byte itself, mixed with
sync, overflow and timestamp packets. This keeps the port-0 payload and drops the rest, so the
output can go into the UART tool like any serial stream:

  python3 scripts/swo.py --input /tmp/swo.fifo | python3 scripts/uart.py --port - --log-prefix swo

'./build.sh swo <target>' (run.sh) sets this up with OpenOCD. Python standard library only.

Docs: docs/guides/console.md "SWO console"; ARMv7-M ARM appendix "ITM and DWT packet protocol".
"""

import argparse
import sys


class ItmDecoder:
	"""Feed it raw bytes in any chunk size; it returns the payload of the wanted stimulus port."""

	def __init__(self, port=0):
		self.port = port
		self.state = 'header'
		self.remaining = 0		#payload bytes still to come for the current packet
		self.keep = False		#whether that payload is the wanted port's
		self.overflows = 0

	def feed(self, data):
		out = bytearray()
		for byte in data:
			if self.state == 'payload':
				if self.keep:
					out.append(byte)
				self.remaining -= 1
				if self.remaining == 0:
					self.state = 'header'
			elif self.state == 'continuation':
				#Timestamp and extension packets: more bytes follow while bit 7 is set
				if not byte & 0x80:
					self.state = 'header'
			elif self.state == 'sync':
				#Sync: at least five 0x00 bytes, then 0x80
				if byte == 0x80:
					self.state = 'header'
				elif byte != 0x00:
					self.state = 'header'
					out += self.feed(bytes([byte]))
			else:
				self._header(byte)
		return bytes(out)

	def _header(self, byte):
		if byte == 0x00:
			self.state = 'sync'
		elif byte == 0x70:
			self.overflows += 1	#the ITM dropped packets: the firmware wrote faster than the pin rate
		elif byte & 0x03:
			#Source packet: bits 1:0 = payload size (1, 2 or 4 bytes), bit 2 = hardware (DWT) source,
			#bits 7:3 = stimulus port
			self.remaining = {1: 1, 2: 2, 3: 4}[byte & 0x03]
			self.keep = not (byte & 0x04) and (byte >> 3) == self.port
			self.state = 'payload'
		elif byte & 0x80:
			#Local timestamp or extension packet with continuation bytes
			self.state = 'continuation'
		#Anything else is a one-byte protocol packet (short timestamp, extension): nothing to keep


def main():
	parser = argparse.ArgumentParser(description='Decode ITM port 0 text from a raw SWO capture')
	parser.add_argument('--input', default='-', help='capture file or FIFO written by OpenOCD (default stdin)')
	parser.add_argument('--port', type=int, default=0, help='ITM stimulus port to keep (default 0)')
	args = parser.parse_args()

	decoder = ItmDecoder(args.port)
	source = sys.stdin.buffer if args.input == '-' else open(args.input, 'rb', buffering=0)
	out = sys.stdout.buffer
	try:
		while True:
			data = source.read1(4096) if hasattr(source, 'read1') else source.read(4096)
			if not data:
				break
			text = decoder.feed(data)
			if text:
				out.write(text)
				out.flush()
	except (KeyboardInterrupt, BrokenPipeError):
		pass
	finally:
		if decoder.overflows:
			print('swo: %d ITM overflow packet(s): output was lost; lower the log rate or raise the SWO rate'
				% decoder.overflows, file=sys.stderr)
	return 0


if __name__ == '__main__':
	sys.exit(main())
