#!/usr/bin/env python3
"""Local web front end for build.sh: build, clean, flash, run, test and collect logs from a browser.

Most buttons run a ./build.sh command (shown above its output), so the command line stays the
one source of truth and anything the page does can be repeated in a terminal. Nucleo LAN smoke
(ping / curl to 192.168.1.61) runs those host tools directly. Commands run in a
pseudo-terminal: tools keep their colours and print line by line, as they would in a terminal.
Output reaches the page through Server-Sent Events (one-way stream, plain HTTP).

Python standard library only. Listens on 127.0.0.1, so only this machine can reach it.

  ./build.sh gui [--port 8765] [--no-browser]

API (JSON):
  GET  /api/config            targets and option values, read from SConstruct; test suites from test/run_tests.sh
  GET  /api/logs              saved logs in build/logs, newest first
  GET  /api/serial/ports      ST-LINK/CDC ports (?host=local|pi); labels for the console picker
  GET  /api/jobs              all jobs: id, title, command, state, exit code
  POST /api/jobs              {"action", "target", "options": {...}, "args": "...", "baud": "..." (uart),
                               "text": "..." or "log": "<name in build/logs>" (decode),
                               "suite": "all" or one of config test_suites (test),
                               "kind": "pc", "board", or "dump" (coverage; dump needs board target);
                               ping-eth / http-eth: host ping/curl to Nucleo 192.168.1.61}
  GET  /api/coverage          pc/board report status: ready, summary text, html URL, .gcda count (board)
  GET  /coverage/pc/...       HTML report files under build/coverage/report/
  GET  /coverage/board/...    HTML report files under build/coverage/board/
  GET  /api/jobs/<id>/stream  output as SSE: "line" events, then one "end" event
  GET  /api/jobs/<id>/tasks   the last task table in the output (the shell's tasks command, the status
                              stack line): {"updated": firmware time, "window": what cpu covers,
                              "tasks": [{name, priority, state, cpu %, cpu_text as printed ("<0.1%"
                              is cpu 0.05), stack_used, stack_size, stack_percent}]}, null where not
                              known; cleared at a boot banner
  POST /api/jobs/<id>/stop    Ctrl-C (SIGINT) to the command's process group, then SIGTERM, SIGKILL
  POST /api/jobs/<id>/clear   drop the output kept so far (the command keeps running)
  POST /api/jobs/<id>/remove  forget a finished job
  POST /api/jobs/<id>/rerun   run a finished job's request again in the same job (output starts empty);
                              {"baud": "..."} for a uart job listens at the page's current BAUD
  POST /api/jobs/<id>/input   {"text": "..."} to a running uart or run job's stdin, exactly as given
                              (the page adds the line ending it shows); uart.py sends it to the board

Docs: docs/guides/gui.md; docs/guides/debug.md (what load/semi/swo/uart do); build.sh help.
"""

import argparse
import ast
import fcntl
import json
import os
import pty
import re
import shlex
import signal
import struct
import subprocess
import sys
import tempfile
import termios
import threading
import time
import webbrowser
from datetime import datetime
from http import HTTPStatus
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import parse_qs, urlparse

REPO_ROOT = Path(__file__).resolve().parents[2]
UART_PY = REPO_ROOT / 'scripts' / 'uart.py'
PI_HOST = os.environ.get('PI_HOST', 'pi@192.168.1.60')
STATIC_DIR = Path(__file__).resolve().parent / 'static'
BUILD_SH = REPO_ROOT / 'build.sh'
LOG_DIR = REPO_ROOT / 'build' / 'logs'	#where uart and semi save their logs (scripts/uart.py)
COV_ROOT = REPO_ROOT / 'build' / 'coverage'
COV_DIRS = {'pc': COV_ROOT / 'report', 'board': COV_ROOT / 'board'}
MAX_LINES = 20000	#per job; older lines are dropped so a day-long UART session doesn't fill memory

#action: (needs a target, board only, runs until stopped). Most are build.sh; ping-eth/http-eth are host tools.
ACTIONS = {
	'build':    (False, False, False),
	'clean':    (False, False, False),
	'openocd':  (False, True,  True),
	'kill-openocd': (False, True, False),	#killall openocd on the host
	'load':     (True,  True,  False),
	'run':      (True,  False, True),
	'uart':     (False, True,  True),
	'semi':     (True,  True,  True),
	'swo':      (True,  True,  True),
	'decode':   (True,  True,  False),
	'analyzer': (False, False, True),
	'test':     (False, False, False),
	'coverage': (False, False, False),	#kind pc|board|dump → ./build.sh coverage <kind> [target]
	'ping-eth': (False, False, False),	#host: ping Nucleo static IP
	'http-eth': (False, False, False),	#host: curl GET http://Nucleo/
	'pi-ops-gui': (False, False, False),	#deploy/update Pi ops GUI
	'pi-sync': (False, False, False),	#scp all board ELFs to Pi images/
}
NUCLEO_ETH_IP = '192.168.1.61'
TEST_SCRIPT = REPO_ROOT / 'test' / 'run_tests.sh'
#Actions whose stdin is a pipe the page can type into: uart (uart.py sends it to the board) and
#run (the pc firmware's console reads stdin). The others get /dev/null.
INPUT_ACTIONS = {'uart', 'run'}
MAX_INPUT = 4096	#bytes per input request
#Options that go to scons as KEY=value, and the SConstruct names their allowed values come from
BUILD_OPTIONS = {'CLOCK': 'clocks', 'LOG': 'log_levels', 'LOG_OUT': 'log_outputs', 'BAUD': 'baud_rates',
	'OPT': 'opt_levels', 'DEMO': 'demos', 'COLOUR': None, 'UART_DMA': 'uart_dma_values',
	'COVERAGE': 'coverage_values'}


def literal_assignments(path, names):
	"""Values of simple top-level assignments (name = [...] / {...}) in a Python file, without running it."""
	found = {}
	tree = ast.parse(path.read_text(), str(path))
	for node in tree.body:
		if isinstance(node, ast.Assign) and len(node.targets) == 1 and isinstance(node.targets[0], ast.Name):
			name = node.targets[0].id
			if name in names:
				try:
					found[name] = ast.literal_eval(node.value)
				except ValueError:
					pass
	return found


def list_serial_ports(host='local'):
	"""ST-LINK / CDC ports for the console picker. host=pi lists on the Pi over SSH."""
	if host == 'local':
		result = subprocess.run([sys.executable, str(UART_PY), '--list-ports'],
			capture_output=True, text=True, cwd=str(REPO_ROOT), timeout=10)
		if result.returncode != 0:
			raise RuntimeError((result.stderr or result.stdout or 'list-ports failed').strip())
		return json.loads(result.stdout)
	if host != 'pi':
		raise ValueError('host must be local or pi')
	#Ensure uart.py is on the Pi, then list there (ACM numbers live on the Pi USB bus).
	subprocess.run(['scp', '-o', 'BatchMode=yes', '-o', 'ConnectTimeout=4',
		str(UART_PY), f'{PI_HOST}:firmware-bench/uart.py'],
		capture_output=True, text=True, timeout=20, check=False)
	remote = subprocess.run(['ssh', '-o', 'BatchMode=yes', '-o', 'ConnectTimeout=4', PI_HOST,
		'mkdir -p ~/firmware-bench && python3 ~/firmware-bench/uart.py --list-ports'],
		capture_output=True, text=True, timeout=25)
	if remote.returncode != 0:
		raise RuntimeError((remote.stderr or remote.stdout or 'pi list-ports failed').strip())
	return json.loads(remote.stdout)


def read_config():
	"""Targets and option values as SConstruct defines them, so the page never offers a stale choice."""
	values = literal_assignments(REPO_ROOT / 'SConstruct',
		{'fw_targets', 'demos', 'log_levels', 'log_outputs', 'clocks', 'baud_rates', 'baud_default',
		'baud_untested', 'uart_dma_values', 'coverage_values'})
	values.update(literal_assignments(REPO_ROOT / 'site_scons' / 'Environments.py', {'opt_levels'}))
	targets = [{'name': name, 'board': board, 'os': os_name} for name, board, os_name in values['fw_targets']]
	options = {
		'CLOCK': {'values': list(values['clocks']), 'default': 'pll400'},
		'LOG': {'values': list(values['log_levels']), 'default': 'dbg'},
		'LOG_OUT': {'values': list(values['log_outputs']), 'default': 'uart'},
		'BAUD': {'values': list(values['baud_rates']), 'default': values['baud_default'],
			'untested': list(values['baud_untested'])},
		'OPT': {'values': list(values['opt_levels']), 'default': '0'},
		'DEMO': {'values': list(values['demos']), 'default': 'none'},
		'COLOUR': {'values': ['1', '0'], 'default': '1'},
		'UART_DMA': {'values': list(values['uart_dma_values']), 'default': '1'},
		'COVERAGE': {'values': list(values['coverage_values']), 'default': '0'},
	}
	actions = {name: {'target': t, 'board': b, 'long': l} for name, (t, b, l) in ACTIONS.items()}
	return {
		'targets': targets, 'options': options, 'actions': actions, 'test_suites': test_suites(),
		'stlink_hosts': ['local', 'pi'],
		'pi_ops_url': os.environ.get('PI_OPS_URL', 'http://192.168.1.60:8765'),
	}


def test_suites():
	"""Suite names from test/run_tests.sh --list, "all" first, so the page offers what the script runs."""
	result = subprocess.run(['bash', str(TEST_SCRIPT), '--list'], cwd=REPO_ROOT, capture_output=True, text=True)
	return ['all'] + result.stdout.split() if result.returncode == 0 else ['all']


ANSI = re.compile(r'\x1b\[[0-9;]*[A-Za-z]')
#"00:00:01.000 I shell  : text": time, level, tag, text (src/services/log.c)
LOG_LINE = re.compile(r'(\d\d:\d\d:\d\d\.\d{3}) [EWID] (\w+) *: (.*?)\s*$')
#A row of the shell's tasks command: name, priority, state, cpu ("12.3%", "<0.1%" or "-"), stack
TASK_ROW = re.compile(r'(\S+) +(\d+) +(\S+) +(\d+\.\d%|<0\.1%|-) +(.*)$')
STACK_USE = re.compile(r'(\S+) (\d+)/(\d+) \((\d+)%\)')
TASK_STATES = {'running', 'ready', 'blocked', 'suspended'}


class TaskTracker:
	"""The last task table the firmware printed, read from its output (src/app/shell.c tasks and
	the "stack" line of src/app/status.c), so the page can draw it without parsing log text."""

	def __init__(self):
		self.reset()

	def reset(self):
		self.tasks = []
		self.updated = None	#firmware time of the last table or stack line
		self.window = None	#what the cpu column covers: the shell's trailer line
		self.pending = None	#rows of a table still being printed

	def add(self, line):
		match = LOG_LINE.search(ANSI.sub('', line))
		if not match:
			return
		time_text, tag, text = match.groups()
		if tag == 'boot' and text.startswith('reset cause'):
			self.reset()	#the firmware started again: its old table is gone
		elif tag == 'shell':
			self.shell_line(time_text, text)
		elif tag == 'stack':
			self.stack_line(time_text, text)

	def shell_line(self, time_text, text):
		if text.split()[:3] == ['task', 'pri', 'state']:
			self.pending = []
			return
		if self.pending is None:
			return
		row = TASK_ROW.match(text)
		if row:
			name, priority, state, cpu, stack = row.groups()
			used = STACK_USE.match(name + ' ' + stack)
			self.pending.append({'name': name, 'priority': int(priority),
				'state': state if state in TASK_STATES else None,
				'cpu': None if cpu == '-' else 0.05 if cpu.startswith('<') else float(cpu[:-1]),
				'cpu_text': None if cpu == '-' else cpu,
				'stack_used': int(used.group(2)) if used else None,
				'stack_size': int(used.group(3)) if used else None,
				'stack_percent': int(used.group(4)) if used else None})
			return
		if text.startswith('... and '):
			return
		#The trailer, or any other shell line if the table was cut short
		self.tasks, self.pending, self.updated = self.pending, None, time_text
		self.window = text if text.startswith('cpu ') else None

	def stack_line(self, time_text, text):
		found = False
		for name, used, size, percent in STACK_USE.findall(text):
			task = next((t for t in self.tasks if t['name'] == name), None)
			if task is None:
				task = {'name': name, 'priority': None, 'state': None, 'cpu': None, 'cpu_text': None}
				self.tasks.append(task)
			task.update(stack_used=int(used), stack_size=int(size), stack_percent=int(percent))
			found = True
		if found:
			self.updated = time_text

	def summary(self):
		return {'updated': self.updated, 'window': self.window, 'tasks': self.tasks}


def display_command(argv):
	"""How the tab shows the command: ./build.sh … for build.sh jobs, else the full argv."""
	if argv and Path(argv[0]).resolve() == BUILD_SH.resolve():
		return ' '.join(shlex.quote(a) for a in ['./build.sh'] + argv[1:])
	return ' '.join(shlex.quote(a) for a in argv)


class Job:
	"""One command (usually build.sh): its process, its output lines and the readers waiting for more."""

	def __init__(self, job_id, title, argv, cleanup=None, request=None):
		self.id = job_id
		self.title = title
		self.argv = argv
		self.command = display_command(argv)
		self.request = request	#what the page asked for, so rerun can build the command again
		self.lines = []
		self.first_line = 0	#number of the first line still kept (after dropping old ones)
		self.state = 'running'
		self.exit_code = None
		self.started = time.time()
		self.cleanup = cleanup
		self.changed = threading.Condition()
		self.process = None
		self.master_fd = None
		self.takes_input = (request or {}).get('action') in INPUT_ACTIONS
		self.task_tracker = TaskTracker()

	def start(self):
		master, slave = pty.openpty()
		#Wide terminal, so tools don't wrap lines for an 80 column screen
		fcntl.ioctl(slave, termios.TIOCSWINSZ, struct.pack('HHHH', 50, 250, 0, 0))
		env = dict(os.environ, PYTHONUNBUFFERED='1')
		self.process = subprocess.Popen(self.argv, cwd=REPO_ROOT,
			stdin=subprocess.PIPE if self.takes_input else subprocess.DEVNULL,
			stdout=slave, stderr=slave, start_new_session=True, env=env)
		os.close(slave)
		self.master_fd = master
		threading.Thread(target=self._read_output, daemon=True).start()

	def _add(self, text):
		with self.changed:
			self.lines.append(text)
			self.task_tracker.add(text)
			if len(self.lines) > MAX_LINES:
				drop = len(self.lines) - MAX_LINES
				del self.lines[:drop]
				self.first_line += drop
			self.changed.notify_all()

	def _read_output(self):
		pending = b''
		while True:
			try:
				data = os.read(self.master_fd, 4096)
			except OSError:	#EIO: every process holding the terminal has exited
				data = b''
			if not data:
				break
			pending += data
			*complete, pending = pending.split(b'\n')
			for raw in complete:
				#the terminal turns \n into \r\n; drop that \r, keep any other
				self._add(raw.removesuffix(b'\r').decode('utf-8', 'replace'))
		if pending:
			self._add(pending.removesuffix(b'\r').decode('utf-8', 'replace'))
		os.close(self.master_fd)
		code = self.process.wait()
		if self.cleanup:
			self.cleanup()
		with self.changed:
			self.exit_code = code
			self.state = 'ok' if code == 0 else ('stopped' if code in (-signal.SIGINT, -signal.SIGTERM, 130, 143) else 'failed')
			self.changed.notify_all()

	def restart(self, argv, cleanup):
		"""Runs again with a fresh command line; streams opened from now on see only the new output."""
		with self.changed:
			if self.state == 'running':
				return False
			self.first_line += len(self.lines)
			self.lines = []
			self.task_tracker.reset()
			self.argv = argv
			self.command = display_command(argv)
			self.cleanup = cleanup
			self.state = 'running'
			self.exit_code = None
			self.started = time.time()
		self.start()
		return True

	def send(self, text):
		"""Writes text to the command's stdin, unchanged, and shows what was sent as an output line
		(escaped, so a line ending is visible). False if the job doesn't take input or has ended."""
		with self.changed:
			if not self.takes_input or self.state != 'running' or self.process.stdin is None:
				return False
		#Shown before it is written, so it comes before any answer to it
		self._add('\u00bb sent "%s"' % text.encode('unicode_escape').decode('ascii').replace('"', '\\"'))
		try:
			self.process.stdin.write(text.encode('utf-8'))
			self.process.stdin.flush()
		except (BrokenPipeError, ValueError):
			self._add('\u00bb not sent: the command has closed its input')
			return False
		return True

	def clear(self):
		"""Forgets the lines so far; open streams carry on with the next new line."""
		with self.changed:
			self.first_line += len(self.lines)
			self.lines = []
			self.task_tracker.reset()
			self.changed.notify_all()

	def tasks(self):
		with self.changed:
			return self.task_tracker.summary()

	def stop(self):
		"""Like Ctrl-C in a terminal: semi and uart clean up (stop OpenOCD, close the log) on SIGINT."""
		if self.state != 'running':
			return
		def escalate():
			for sig, wait in ((signal.SIGINT, 3), (signal.SIGTERM, 2), (signal.SIGKILL, 0)):
				try:
					os.killpg(self.process.pid, sig)
				except ProcessLookupError:
					return
				deadline = time.time() + wait
				while time.time() < deadline:
					if self.process.poll() is not None:
						return
					time.sleep(0.1)
		threading.Thread(target=escalate, daemon=True).start()

	def summary(self):
		return {'id': self.id, 'title': self.title, 'command': self.command, 'state': self.state,
			'exit_code': self.exit_code, 'started': self.started, 'input': self.takes_input}


class Jobs:
	def __init__(self):
		self.lock = threading.Lock()
		self.jobs = {}
		self.next_id = 1

	def start(self, request, config):
		argv, title, cleanup = command_for(request, config)
		with self.lock:
			job = Job(self.next_id, title, argv, cleanup, request)
			self.jobs[job.id] = job
			self.next_id += 1
		job.start()
		return job

	def rerun(self, job, config, changes):
		"""The request is checked again: a decode's temporary file is gone, a saved log may be too.
		changes: request fields the page has changed since; only a uart job's baud (the BAUD option)."""
		request = dict(job.request)
		if job.request.get('action') == 'uart' and 'baud' in changes:
			request['baud'] = changes['baud']
		argv, _, cleanup = command_for(request, config)
		if not job.restart(argv, cleanup):
			if cleanup:
				cleanup()
			raise BadRequest('job %d is still running' % job.id)
		job.request = request
		return job

	def get(self, job_id):
		with self.lock:
			return self.jobs.get(job_id)

	def all(self):
		with self.lock:
			return list(self.jobs.values())

	def remove(self, job_id):
		with self.lock:
			job = self.jobs.get(job_id)
			if job and job.state != 'running':
				del self.jobs[job_id]
				return True
		return False


class BadRequest(Exception):
	pass


def command_for(request, config):
	"""Argument list for one request, checked against the known actions and option values.
	Usually ./build.sh …; ping-eth / http-eth are host ping/curl to the Nucleo."""
	action = request.get('action')
	if action not in ACTIONS:
		raise BadRequest('unknown action: %r' % action)
	needs_target, board_only, _ = ACTIONS[action]
	targets = {t['name']: t for t in config['targets']}
	target = request.get('target') or ''
	if target and target not in targets:
		raise BadRequest('unknown target: %r' % target)
	if needs_target and not target:
		raise BadRequest(action + ' needs a target')
	if board_only and target and targets[target]['board'] == 'pc':
		raise BadRequest(action + ' is for board targets, not ' + target)
	if action == 'run' and targets[target]['board'] != 'pc':
		raise BadRequest('run is for the pc target; use load or semi for the board')

	stlink = str(request.get('stlink_host') or os.environ.get('STLINK_HOST') or 'local')
	if stlink not in ('local', 'pi'):
		raise BadRequest('stlink_host must be local or pi')

	if action == 'ping-eth':
		return (['ping', '-c', '5', '-W', '1', NUCLEO_ETH_IP],
			'ping ' + NUCLEO_ETH_IP, None)
	if action == 'http-eth':
		url = 'http://%s/' % NUCLEO_ETH_IP
		return (['curl', '-sS', '-v', '--max-time', '5', url], 'curl ' + url, None)
	if action == 'pi-ops-gui':
		return ([str(BUILD_SH), 'pi-ops-gui', 'install'], 'Update Pi ops', None)
	if action == 'pi-sync':
		return ([str(BUILD_SH), 'pi-sync'], 'Sync images → Pi', None)

	#ST-LINK on Pi: call pi-* wrappers explicitly (do not rely on env alone).
	if stlink == 'pi' and action in ('openocd', 'kill-openocd', 'load', 'uart'):
		if action == 'openocd':
			return ([str(BUILD_SH), 'pi-openocd'], 'openocd (ST-LINK on Pi)', None)
		if action == 'kill-openocd':
			return ([str(BUILD_SH), 'pi-kill-openocd'], 'kill-openocd (ST-LINK on Pi)', None)
		if action == 'load':
			return ([str(BUILD_SH), 'pi-load', target], 'load %s (ST-LINK on Pi)' % target, None)
		#uart — baud + extra args like the local path
		argv = [str(BUILD_SH), 'pi-uart']
		try:
			extra = shlex.split(request.get('args') or '')
		except ValueError as error:
			raise BadRequest('extra arguments: %s' % error)
		baud = str(request.get('baud') or '')
		if baud and '--baud' not in extra:
			if baud not in config['options']['BAUD']['values']:
				raise BadRequest('BAUD=%s is not one of %s' % (baud, config['options']['BAUD']['values']))
			if baud != config['options']['BAUD']['default']:
				argv += ['--baud', baud]
		argv += extra
		return (argv, 'uart (ST-LINK on Pi)', None)
	if stlink == 'pi' and action in ('semi', 'swo'):
		raise BadRequest('semi/swo need ST-LINK on this PC (OpenOCD capture); use UART with ST-LINK on Pi, or move the cable')

	argv = [str(BUILD_SH)]
	cleanup = None
	if action == 'build':
		for key, value in (request.get('options') or {}).items():
			if key not in BUILD_OPTIONS:
				raise BadRequest('unknown option: %r' % key)
			if str(value) not in config['options'][key]['values']:
				raise BadRequest('%s=%s is not one of %s' % (key, value, config['options'][key]['values']))
			if str(value) != config['options'][key]['default']:
				argv.append('%s=%s' % (key, value))
		if target:
			argv.append(target)
		title = 'build ' + (target or 'all')
	elif action == 'decode' and request.get('log'):
		argv += ['decode', target, str(saved_log(request['log']))]
		title = 'decode ' + target + ' ' + request['log']
	elif action == 'decode':
		text = request.get('text') or ''
		if 'fault' not in text:
			raise BadRequest('no fault lines (they contain "fault") in the text to decode')
		handle, path = tempfile.mkstemp(prefix='fault_', suffix='.log')
		with os.fdopen(handle, 'w') as f:
			f.write(text)
		argv += ['decode', target, path]
		cleanup = lambda: os.unlink(path)
		title = 'decode ' + target + (' ' + str(request['source'])[:40] if request.get('source') else '')
	elif action == 'test':
		suite = str(request.get('suite') or 'all')
		if suite not in config['test_suites']:
			raise BadRequest('unknown test suite: %r (one of %s)' % (suite, config['test_suites']))
		argv += ['test'] + ([] if suite == 'all' else [suite])
		title = 'test ' + suite
	elif action == 'coverage':
		kind = str(request.get('kind') or '')
		if kind not in ('pc', 'board', 'dump'):
			raise BadRequest('coverage needs kind "pc", "board", or "dump"')
		argv += ['coverage', kind]
		title = 'coverage ' + kind
		if kind == 'dump':
			if not target:
				raise BadRequest('coverage dump needs a board target')
			if targets[target]['board'] == 'pc':
				raise BadRequest('coverage dump is for board targets, not ' + target)
			argv.append(target)
			title += ' ' + target
			if stlink == 'pi':
				title += ' (ST-LINK on Pi)'
				argv = ['env', 'STLINK_HOST=pi'] + argv
	else:
		argv.append(action)
		if target:
			argv.append(target)
		title = action + (' ' + target if target else '')
	if action in ('uart', 'semi', 'swo'):
		try:
			extra = shlex.split(request.get('args') or '')
		except ValueError as error:
			raise BadRequest('extra arguments: %s' % error)
		#The page's BAUD build option, so the console listens at the rate the image was built for;
		#like the build options, the default isn't written out, and --baud in the extra arguments wins
		baud = str(request.get('baud') or '')
		if action == 'uart' and baud and '--baud' not in extra:
			if baud not in config['options']['BAUD']['values']:
				raise BadRequest('BAUD=%s is not one of %s' % (baud, config['options']['BAUD']['values']))
			if baud != config['options']['BAUD']['default']:
				argv += ['--baud', baud]
		argv += extra
	return argv, title, cleanup


def saved_logs():
	"""Logs in build/logs, newest first: name, size in bytes, modification time."""
	if not LOG_DIR.is_dir():
		return []
	files = sorted((f for f in LOG_DIR.iterdir() if f.is_file()), key=lambda f: f.stat().st_mtime, reverse=True)
	return [{'name': f.name, 'size': f.stat().st_size, 'mtime': f.stat().st_mtime} for f in files]


def saved_log(name):
	"""Path of one log by name; only plain file names inside build/logs are accepted."""
	path = (LOG_DIR / str(name)).resolve()
	if path.parent != LOG_DIR.resolve() or not path.is_file():
		raise BadRequest('no such log in build/logs: %r' % name)
	return path


def board_gcda():
	"""On-target .gcda under H7 trees only (not host pc/pthread objects that share build/scons/libs)."""
	roots = [
		REPO_ROOT / 'build' / 'scons' / 'libs' / 'app' / 'h7',
		REPO_ROOT / 'build' / 'scons' / 'libs' / 'services' / 'h7',
		REPO_ROOT / 'build' / 'scons' / 'libs' / 'bsp' / 'h7',
		REPO_ROOT / 'build' / 'scons' / 'libs' / 'os' / 'rtos',
	]
	found = []
	for root in roots:
		if root.is_dir():
			found.extend(root.rglob('*.gcda'))
	return found


def local_time_text(mtime):
	"""Host local timezone string for the GUI (PC clock), e.g. 2026-12-12 12:05:01 IST."""
	return datetime.fromtimestamp(mtime).astimezone().strftime('%Y-%m-%d %H:%M:%S %Z')


def coverage_status():
	"""Whether each gcovr report exists, its summary text, and how many board .gcda files are present."""
	status = {'gcda_count': len(board_gcda())}
	for kind, directory in COV_DIRS.items():
		index = directory / 'index.html'
		summary = directory / 'summary.txt'
		mtime = index.stat().st_mtime if index.is_file() else None
		status[kind] = {
			'ready': index.is_file(),
			'html': '/coverage/%s/index.html' % kind if index.is_file() else None,
			'summary': summary.read_text() if summary.is_file() else None,
			'mtime': mtime,
			'mtime_local': local_time_text(mtime) if mtime is not None else None,
		}
	return status


def coverage_file(kind, rel):
	"""A file under build/coverage/report or board; only paths inside that directory are accepted."""
	if kind not in COV_DIRS:
		return None
	root = COV_DIRS[kind].resolve()
	if not root.is_dir():
		return None
	path = (root / rel).resolve()
	if root not in path.parents and path != root:
		return None
	return path if path.is_file() else None


class Handler(BaseHTTPRequestHandler):
	server_version = 'firmware-gui'

	def log_message(self, fmt, *args):
		pass	#the page shows what happens; keep the terminal quiet

	def send_json(self, value, status=HTTPStatus.OK):
		body = json.dumps(value).encode()
		self.send_response(status)
		self.send_header('Content-Type', 'application/json')
		self.send_header('Content-Length', str(len(body)))
		self.end_headers()
		self.wfile.write(body)

	def read_json(self):
		length = int(self.headers.get('Content-Length') or 0)
		if length == 0:
			return {}
		try:
			return json.loads(self.rfile.read(length))
		except json.JSONDecodeError:
			raise BadRequest('body is not JSON')

	def job_from_path(self, parts):
		try:
			job = self.server.jobs.get(int(parts[2]))
		except ValueError:
			job = None
		if job is None:
			self.send_json({'error': 'no such job'}, HTTPStatus.NOT_FOUND)
		return job

	def do_GET(self):
		parsed = urlparse(self.path)
		path = parsed.path
		parts = path.strip('/').split('/')
		if path == '/api/config':
			self.send_json(read_config())
		elif path == '/api/jobs':
			self.send_json([job.summary() for job in self.server.jobs.all()])
		elif path == '/api/logs':
			self.send_json(saved_logs())
		elif path == '/api/serial/ports':
			host = (parse_qs(parsed.query).get('host') or ['local'])[0]
			try:
				self.send_json(list_serial_ports(host))
			except Exception as error:
				self.send_json({'error': str(error), 'ports': []}, HTTPStatus.BAD_GATEWAY)
		elif path == '/api/coverage':
			self.send_json(coverage_status())
		elif len(parts) >= 2 and parts[0] == 'coverage' and parts[1] in COV_DIRS:
			rel = '/'.join(parts[2:]) or 'index.html'
			file = coverage_file(parts[1], rel)
			if file:
				self.send_file(file)
			else:
				self.send_json({'error': 'no such coverage file'}, HTTPStatus.NOT_FOUND)
		elif len(parts) == 4 and parts[:2] == ['api', 'jobs'] and parts[3] == 'stream':
			job = self.job_from_path(parts)
			if job:
				self.stream(job)
		elif len(parts) == 4 and parts[:2] == ['api', 'jobs'] and parts[3] == 'tasks':
			job = self.job_from_path(parts)
			if job:
				self.send_json(job.tasks())
		else:
			self.static(path)

	def do_POST(self):
		parts = self.path.strip('/').split('/')
		try:
			if parts == ['api', 'jobs']:
				job = self.server.jobs.start(self.read_json(), self.server.config)
				self.send_json(job.summary(), HTTPStatus.CREATED)
			elif len(parts) == 4 and parts[:2] == ['api', 'jobs'] and parts[3] in ('stop', 'clear', 'remove', 'rerun', 'input'):
				job = self.job_from_path(parts)
				if job and parts[3] == 'stop':
					job.stop()
					self.send_json(job.summary())
				elif job and parts[3] == 'clear':
					job.clear()
					self.send_json(job.summary())
				elif job and parts[3] == 'input':
					text = self.read_json().get('text')
					if not isinstance(text, str) or not text or len(text.encode('utf-8')) > MAX_INPUT:
						raise BadRequest('input: "text" must be a string of 1..%d bytes' % MAX_INPUT)
					if not job.send(text):
						raise BadRequest('job %d does not take input (only running uart and run jobs do)' % job.id)
					self.send_json(job.summary())
				elif job and parts[3] == 'rerun':
					self.send_json(self.server.jobs.rerun(job, self.server.config, self.read_json()).summary())
				elif job:
					removed = self.server.jobs.remove(job.id)
					self.send_json({'removed': removed}, HTTPStatus.OK if removed else HTTPStatus.CONFLICT)
			else:
				self.send_json({'error': 'not found'}, HTTPStatus.NOT_FOUND)
		except BadRequest as error:
			self.send_json({'error': str(error)}, HTTPStatus.BAD_REQUEST)

	def stream(self, job):
		"""Sends every line from the start, then new ones as they come, then an "end" event."""
		self.send_response(HTTPStatus.OK)
		self.send_header('Content-Type', 'text/event-stream')
		self.send_header('Cache-Control', 'no-cache')
		self.end_headers()
		sent = 0	#absolute line number of the next line to send
		try:
			while True:
				with job.changed:
					while sent >= job.first_line + len(job.lines) and job.state == 'running':
						if not job.changed.wait(timeout=15):
							break
					start = max(sent, job.first_line)
					new = job.lines[start - job.first_line:]
					sent = start + len(new)
					finished = job.state != 'running' and sent >= job.first_line + len(job.lines)
					summary = job.summary()
				if new:
					payload = ''.join('event: line\ndata: %s\n\n' % json.dumps(line) for line in new)
					self.wfile.write(payload.encode())
				elif not finished:
					self.wfile.write(b': keep-alive\n\n')
				if finished:
					self.wfile.write(('event: end\ndata: %s\n\n' % json.dumps(summary)).encode())
					self.wfile.flush()
					return
				self.wfile.flush()
		except (BrokenPipeError, ConnectionResetError):
			pass	#page closed or reloaded; the job keeps running

	def send_file(self, file):
		types = {'.html': 'text/html', '.js': 'text/javascript', '.css': 'text/css', '.svg': 'image/svg+xml',
			'.txt': 'text/plain', '.png': 'image/png'}
		body = file.read_bytes()
		ctype = types.get(file.suffix, 'application/octet-stream')
		if ctype.startswith('text/') or ctype.endswith('javascript') or ctype.endswith('xml'):
			ctype += '; charset=utf-8'
		self.send_response(HTTPStatus.OK)
		self.send_header('Content-Type', ctype)
		self.send_header('Content-Length', str(len(body)))
		self.send_header('Cache-Control', 'no-store')
		self.end_headers()
		self.wfile.write(body)

	def static(self, path):
		name = 'index.html' if path in ('', '/') else path.lstrip('/')
		file = (STATIC_DIR / name).resolve()
		if STATIC_DIR not in file.parents or not file.is_file():
			self.send_json({'error': 'not found'}, HTTPStatus.NOT_FOUND)
			return
		self.send_file(file)


def main():
	parser = argparse.ArgumentParser(description='Web front end for build.sh')
	parser.add_argument('--port', type=int, default=8765, help='port on 127.0.0.1 (default 8765, 0 = any free one)')
	parser.add_argument('--no-browser', action='store_true', help="don't open the page in a browser")
	args = parser.parse_args()

	server = ThreadingHTTPServer(('127.0.0.1', args.port), Handler)
	server.daemon_threads = True
	server.jobs = Jobs()
	server.config = read_config()
	#Ctrl-C and kill both end up in the cleanup below (a shell's background job starts with SIGINT ignored)
	def interrupt(signum, frame):
		raise KeyboardInterrupt
	signal.signal(signal.SIGINT, interrupt)
	signal.signal(signal.SIGTERM, interrupt)
	url = 'http://127.0.0.1:%d/' % server.server_address[1]
	print('gui: %s  (Ctrl-C stops the server and every command it started)' % url, flush=True)
	if not args.no_browser:
		threading.Thread(target=webbrowser.open, args=(url,), daemon=True).start()
	try:
		server.serve_forever()
	except KeyboardInterrupt:
		pass
	finally:
		for job in server.jobs.all():
			if job.state == 'running':
				try:
					os.killpg(job.process.pid, signal.SIGINT)
				except ProcessLookupError:
					pass
		server.server_close()
	return 0


if __name__ == '__main__':
	sys.exit(main())
