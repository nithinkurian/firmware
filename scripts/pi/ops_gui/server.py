#!/usr/bin/env python3
"""Thin bench ops GUI for the Pi (roadmap #31–35).

OpenOCD / Load, UART (ST-LINK VCP or MCU CDC), ping/curl Nucleo .61, tail ~/bench_watch.log.
Not the full build GUI — Cursor/build stay on the PC.

  python3 server.py [--port 8765] [--bind 0.0.0.0] [--uart /dev/ttyACM0] [--baud 115200]

Browse from the PC: http://192.168.1.60:8765
"""

from __future__ import annotations

import argparse
import json
import os
import re
import subprocess
import threading
import time
from http import HTTPStatus
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import parse_qs, urlparse

try:
	import serial
except ImportError:
	serial = None

#list_ports from scripts/uart.py (repo) or ~/firmware-bench/uart.py (Pi deploy)
def _import_list_ports():
	here = Path(__file__).resolve()
	candidates = [
		here.parents[2] / 'uart.py',					# scripts/pi/ops_gui → scripts/uart.py
		Path.home() / 'firmware-bench' / 'uart.py',
	]
	for path in candidates:
		if path.is_file():
			import importlib.util
			spec = importlib.util.spec_from_file_location('fw_uart', path)
			mod = importlib.util.module_from_spec(spec)
			spec.loader.exec_module(mod)
			return mod.list_ports
	raise ImportError('uart.py with list_ports not found (deploy scripts/uart.py too)')


list_ports = _import_list_ports()

NUCLEO_IP = os.environ.get('NUCLEO_IP', '192.168.1.61')
WATCH_LOG = Path(os.environ.get('BENCH_WATCH_LOG', str(Path.home() / 'bench_watch.log')))
IMAGES_DIR = Path.home() / 'firmware-bench' / 'images'
STATIC = Path(__file__).resolve().parent / 'static'
MAX_LINES = 5000
ANSI_RE = re.compile(r'\x1b\[[0-9;]*[A-Za-z]')
#Same list / default as SConstruct baud_rates / baud_default.
BAUD_RATES = ['9600', '19200', '38400', '57600', '115200', '230400', '460800', '921600',
	'1000000', '2000000', '3000000', '4000000']
BAUD_DEFAULT = '115200'


def list_images():
	"""Board ELFs synced from the PC (pi-sync / pi-load)."""
	out = []
	if IMAGES_DIR.is_dir():
		for path in sorted(IMAGES_DIR.glob('*.elf')):
			st = path.stat()
			out.append({
				'id': path.stem,
				'path': str(path),
				'size': st.st_size,
				'mtime': st.st_mtime,
			})
	legacy = Path.home() / 'firmware-bench' / 'firmware.elf'
	if not out and legacy.is_file():
		st = legacy.stat()
		out.append({
			'id': 'firmware',
			'path': str(legacy),
			'size': st.st_size,
			'mtime': st.st_mtime,
		})
	return out


class UartSession:
	def __init__(self, port: str, baud: int):
		self.port = port
		self.baud = baud
		self.ser = None
		self.lock = threading.Lock()
		self.lines: list[str] = []
		self.cond = threading.Condition(self.lock)
		self._stop = threading.Event()
		self._thread = None

	def start(self):
		if serial is None:
			raise RuntimeError('pyserial missing — sudo apt install python3-serial')
		self.ser = serial.Serial(self.port, self.baud, timeout=0.2)
		self._stop.clear()
		self._thread = threading.Thread(target=self._reader, daemon=True)
		self._thread.start()

	def stop(self):
		self._stop.set()
		if self._thread:
			self._thread.join(timeout=2)
		if self.ser and self.ser.is_open:
			self.ser.close()
		self.ser = None

	def _reader(self):
		buf = b''
		while not self._stop.is_set():
			try:
				chunk = self.ser.read(4096) if self.ser else b''
			except Exception as exc:
				with self.cond:
					self.lines.append(f'[uart error] {exc}')
					self.cond.notify_all()
				break
			if not chunk:
				continue
			buf += chunk
			while b'\n' in buf:
				line, buf = buf.split(b'\n', 1)
				text = line.decode('utf-8', 'replace').rstrip('\r')
				with self.cond:
					self.lines.append(text)
					if len(self.lines) > MAX_LINES:
						self.lines = self.lines[-MAX_LINES:]
					self.cond.notify_all()

	def write(self, data: str):
		if not self.ser or not self.ser.is_open:
			raise RuntimeError('UART not open')
		self.ser.write(data.encode('utf-8'))
		self.ser.flush()

	def snapshot(self):
		with self.lock:
			return list(self.lines)


def ansi_strip(s: str) -> str:
	return ANSI_RE.sub('', s)


def run_cmd(argv: list[str], timeout: float = 15) -> tuple[int, str]:
	try:
		p = subprocess.run(argv, capture_output=True, text=True, timeout=timeout)
		out = (p.stdout or '') + (p.stderr or '')
		return p.returncode, out
	except Exception as exc:
		return 1, str(exc)


class State:
	def __init__(self, uart_port: str, baud: int):
		self.uart_port = uart_port
		self.baud = baud
		self.uart: UartSession | None = None
		self.lock = threading.Lock()


def make_handler(state: State):
	class Handler(BaseHTTPRequestHandler):
		def log_message(self, fmt, *args):
			pass

		def _send(self, code, body: bytes, content_type: str):
			self.send_response(code)
			self.send_header('Content-Type', content_type)
			self.send_header('Content-Length', str(len(body)))
			self.send_header('Cache-Control', 'no-store')
			self.end_headers()
			self.wfile.write(body)

		def _json(self, code, obj):
			self._send(code, json.dumps(obj).encode(), 'application/json')

		def do_GET(self):
			path = urlparse(self.path).path
			if path in ('/', '/index.html'):
				return self._file(STATIC / 'index.html', 'text/html; charset=utf-8')
			if path == '/app.js':
				return self._file(STATIC / 'app.js', 'application/javascript; charset=utf-8')
			if path == '/style.css':
				return self._file(STATIC / 'style.css', 'text/css; charset=utf-8')
			if path == '/api/status':
				with state.lock:
					uart_on = state.uart is not None
				images = list_images()
				return self._json(HTTPStatus.OK, {
					'nucleo_ip': NUCLEO_IP,
					'uart_port': state.uart_port,
					'baud': state.baud,
					'baud_rates': BAUD_RATES,
					'baud_default': BAUD_DEFAULT,
					'uart_open': uart_on,
					'watch_log': str(WATCH_LOG),
					'watch_exists': WATCH_LOG.is_file(),
					'pyserial': serial is not None,
					'images': images,
				})
			if path == '/api/images':
				return self._json(HTTPStatus.OK, {'images': list_images()})
			if path == '/api/serial/ports':
				ports = list_ports()
				return self._json(HTTPStatus.OK, {'ports': ports})
			if path == '/api/watch':
				qs = parse_qs(urlparse(self.path).query)
				n = int(qs.get('n', ['40'])[0])
				if not WATCH_LOG.is_file():
					return self._json(HTTPStatus.OK, {'lines': [], 'missing': True})
				lines = WATCH_LOG.read_text(errors='replace').splitlines()[-n:]
				return self._json(HTTPStatus.OK, {'lines': lines, 'missing': False})
			if path == '/api/uart/stream':
				return self._uart_sse()
			self._send(HTTPStatus.NOT_FOUND, b'not found', 'text/plain')

		def do_POST(self):
			path = urlparse(self.path).path
			length = int(self.headers.get('Content-Length', 0))
			raw = self.rfile.read(length) if length else b'{}'
			try:
				body = json.loads(raw.decode() or '{}')
			except json.JSONDecodeError:
				return self._json(HTTPStatus.BAD_REQUEST, {'error': 'bad json'})

			if path == '/api/ping':
				rc, out = run_cmd(['ping', '-c', '3', '-W', '2', NUCLEO_IP])
				return self._json(HTTPStatus.OK, {'ok': rc == 0, 'output': out})
			if path == '/api/http':
				rc, out = run_cmd(['curl', '-fsS', '--connect-timeout', '3', '--max-time', '5',
					f'http://{NUCLEO_IP}/'])
				return self._json(HTTPStatus.OK, {'ok': rc == 0, 'output': out})
			if path == '/api/uart/open':
				port = (body.get('port') or state.uart_port or '/dev/ttyACM0').strip()
				baud = int(body.get('baud') or state.baud or 115200)
				with state.lock:
					if state.uart:
						if state.uart.port == port and state.uart.baud == baud:
							return self._json(HTTPStatus.OK, {'ok': True, 'already': True})
						state.uart.stop()
						state.uart = None
					try:
						state.uart_port = port
						state.baud = baud
						sess = UartSession(port, baud)
						sess.start()
						state.uart = sess
					except Exception as exc:
						return self._json(HTTPStatus.OK, {'ok': False, 'error': str(exc)})
				return self._json(HTTPStatus.OK, {'ok': True, 'port': port, 'baud': baud})
			if path == '/api/uart/close':
				with state.lock:
					if state.uart:
						state.uart.stop()
						state.uart = None
				return self._json(HTTPStatus.OK, {'ok': True})
			if path == '/api/uart/send':
				text = body.get('text', '')
				ending = body.get('ending', '\n')
				with state.lock:
					uart = state.uart
				if not uart:
					return self._json(HTTPStatus.OK, {'ok': False, 'error': 'uart closed'})
				try:
					uart.write(text + ending)
				except Exception as exc:
					return self._json(HTTPStatus.OK, {'ok': False, 'error': str(exc)})
				return self._json(HTTPStatus.OK, {'ok': True})
			if path == '/api/load':
				#Flash a synced image (id from /api/images) or legacy firmware.elf.
				image_id = str(body.get('image') or '').strip()
				images = {i['id']: Path(i['path']) for i in list_images()}
				if image_id and image_id in images:
					elf = images[image_id]
				elif image_id:
					return self._json(HTTPStatus.OK, {
						'ok': False,
						'output': f'unknown image {image_id!r} — on PC: Sync images → Pi or ./build.sh pi-sync',
					})
				elif 'firmware' in images:
					elf = images['firmware']
				elif images:
					elf = next(iter(images.values()))
				else:
					return self._json(HTTPStatus.OK, {
						'ok': False,
						'output': f'no images in {IMAGES_DIR} — on PC: Sync images → Pi or ./build.sh pi-sync / pi-load',
					})
				st = elf.stat()
				header = f'programming {elf} ({st.st_size} bytes, mtime {time.strftime("%Y-%m-%d %H:%M:%S", time.localtime(st.st_mtime))})\n'
				with state.lock:
					if state.uart:
						state.uart.stop()
						state.uart = None
				rc, out = run_cmd([
					'openocd', '-f', 'board/st_nucleo_h743zi.cfg',
					'-c', f'program {elf} verify reset exit',
				], timeout=120)
				return self._json(HTTPStatus.OK, {'ok': rc == 0, 'output': header + out})
			if path == '/api/openocd':
				#GDB server for PC ./build.sh pi-debug / coverage dump (bind LAN :3333).
				with state.lock:
					if state.uart:
						state.uart.stop()
						state.uart = None
				run_cmd(['killall', 'openocd'], timeout=5)
				time.sleep(0.3)
				log = Path('/tmp/openocd_bench.log')
				try:
					with open(log, 'w') as logf:
						subprocess.Popen(
							['openocd', '-f', 'board/st_nucleo_h743zi.cfg',
								'-c', 'bindto 0.0.0.0', '-c', 'init', '-c', 'arm semihosting enable'],
							stdout=logf, stderr=subprocess.STDOUT, start_new_session=True)
				except Exception as exc:
					return self._json(HTTPStatus.OK, {'ok': False, 'output': str(exc)})
				ok = False
				for _ in range(20):
					time.sleep(0.25)
					rc, _ = run_cmd(['bash', '-c', 'ss -ltn 2>/dev/null | grep -q ":3333 "'], timeout=2)
					if rc == 0:
						ok = True
						break
				tail = log.read_text(errors='replace')[-2000:] if log.is_file() else ''
				return self._json(HTTPStatus.OK, {
					'ok': ok,
					'output': ('listening :3333 (LAN)\n' if ok else 'failed to open :3333\n') + tail,
				})
			if path == '/api/kill-openocd':
				rc, out = run_cmd(['killall', 'openocd'], timeout=5)
				return self._json(HTTPStatus.OK, {
					'ok': True,
					'output': out.strip() or ('stopped' if rc == 0 else 'none running'),
				})
			self._send(HTTPStatus.NOT_FOUND, b'not found', 'text/plain')

		def _file(self, path: Path, content_type: str):
			if not path.is_file():
				return self._send(HTTPStatus.NOT_FOUND, b'missing static', 'text/plain')
			data = path.read_bytes()
			self._send(HTTPStatus.OK, data, content_type)

		def _uart_sse(self):
			self.send_response(HTTPStatus.OK)
			self.send_header('Content-Type', 'text/event-stream')
			self.send_header('Cache-Control', 'no-cache')
			self.send_header('Connection', 'keep-alive')
			self.end_headers()
			idx = 0
			try:
				while True:
					with state.lock:
						uart = state.uart
					if uart is None:
						self.wfile.write(b'event: status\ndata: {"open":false}\n\n')
						self.wfile.flush()
						time.sleep(0.5)
						continue
					with uart.cond:
						while idx >= len(uart.lines):
							uart.cond.wait(timeout=1.0)
							if self._stop_requested():
								return
							break
						batch = uart.lines[idx:]
						idx = len(uart.lines)
					for line in batch:
						#Keep ANSI; the page renders like the PC GUI (ansiToHtml).
						payload = json.dumps({'line': line})
						self.wfile.write(f'event: line\ndata: {payload}\n\n'.encode())
					self.wfile.flush()
			except (BrokenPipeError, ConnectionResetError):
				return

		def _stop_requested(self):
			return False

	return Handler


def main():
	ap = argparse.ArgumentParser(description='Pi bench ops GUI')
	ap.add_argument('--port', type=int, default=8765)
	ap.add_argument('--bind', default='0.0.0.0')
	ap.add_argument('--uart', default=os.environ.get('UART_PORT', '/dev/ttyACM0'))
	ap.add_argument('--baud', type=int, default=int(os.environ.get('UART_BAUD', BAUD_DEFAULT)))
	args = ap.parse_args()

	state = State(args.uart, args.baud)
	httpd = ThreadingHTTPServer((args.bind, args.port), make_handler(state))
	print(f'ops GUI http://{args.bind}:{args.port}  uart={args.uart}@{args.baud}  nucleo={NUCLEO_IP}',
		flush=True)
	try:
		httpd.serve_forever()
	except KeyboardInterrupt:
		pass
	finally:
		with state.lock:
			if state.uart:
				state.uart.stop()
		httpd.server_close()


if __name__ == '__main__':
	main()
