#!/usr/bin/env python3
"""Tests for scripts/gui/server.py, the web front end of build.sh. Needs no board or browser:
starts the server on a free port, checks request validation, then builds and runs the pc target
through it and stops the running firmware like the Stop button does.

  python3 test/test_gui_server.py
"""

import json
import re
import subprocess
import sys
import time
import unittest
import urllib.error
import urllib.request
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[1]
SERVER = REPO_ROOT / 'scripts' / 'gui' / 'server.py'
sys.path.insert(0, str(SERVER.parent))
import server	#noqa: E402, for TaskTracker


class TaskTrackerTest(unittest.TestCase):
	"""The task table read from firmware output: lines as each backend prints them."""

	def feed(self, tracker, text):
		for line in text.strip('\n').split('\n'):
			tracker.add(line + '\r')	#log lines end in \r\n; the server keeps the \r

	def test_custom_rtos_table_then_stack_line(self):
		tracker = server.TaskTracker()
		self.feed(tracker, '''
00:00:05.000 I shell  : > tasks
\x1b[32m00:00:05.000 I shell  : task       pri  state        cpu  stack used/size\x1b[0m
00:00:05.000 I shell  : idle         0  ready      91.2%  96/256 (37%)
00:00:05.000 I shell  : timer        7  blocked    <0.1%  400/2048 (19%)
00:00:05.000 I shell  : console      2  running     8.4%  1600/2048 (78%)
00:00:05.000 I shell  : cpu over the last 2000 ms''')
		summary = tracker.summary()
		self.assertEqual(summary['updated'], '00:00:05.000')
		self.assertEqual(summary['window'], 'cpu over the last 2000 ms')
		self.assertEqual([t['name'] for t in summary['tasks']], ['idle', 'timer', 'console'])
		self.assertEqual(summary['tasks'][2], {'name': 'console', 'priority': 2, 'state': 'running', 'cpu': 8.4,
			'cpu_text': '8.4%', 'stack_used': 1600, 'stack_size': 2048, 'stack_percent': 78})
		self.assertEqual((summary['tasks'][1]['cpu'], summary['tasks'][1]['cpu_text']), (0.05, '<0.1%'))
		#The status report's stack line updates the stack bars and leaves the rest
		self.feed(tracker, '00:00:10.000 I stack  : idle 100/256 (39%), timer 400/2048 (19%)')
		summary = tracker.summary()
		self.assertEqual(summary['updated'], '00:00:10.000')
		self.assertEqual((summary['tasks'][0]['stack_used'], summary['tasks'][0]['cpu']), (100, 91.2))
		#A new boot banner: the old table is gone
		self.feed(tracker, '00:00:00.300 I boot   : reset cause: software reset')
		self.assertEqual(tracker.summary(), {'updated': None, 'window': None, 'tasks': []})

	def test_pc_and_cut_short_tables(self):
		tracker = server.TaskTracker()
		self.feed(tracker, '''
00:00:01.000 I shell  : task       pri  state        cpu  stack used/size
00:00:01.000 I shell  : timer        7  -           0.0%  -
00:00:01.000 I shell  : console      2  running     0.0%  -
00:00:01.000 I shell  : ... and 2 more
00:00:01.000 I shell  : cpu since the start''')
		tasks = tracker.summary()['tasks']
		self.assertEqual(tasks[0], {'name': 'timer', 'priority': 7, 'state': None, 'cpu': 0.0, 'cpu_text': '0.0%',
			'stack_used': None, 'stack_size': None, 'stack_percent': None})
		self.assertEqual(len(tasks), 2)
		#Rows without a trailer end at the next shell line; other tags in between don't matter
		self.feed(tracker, '''
00:00:02.000 I shell  : task       pri  state        cpu  stack used/size
00:00:02.000 I shell  : idle         0  ready          -  -
00:00:02.000 D gpio   : YELLOW on
00:00:02.100 I shell  : > help''')
		summary = tracker.summary()
		self.assertEqual(([t['name'] for t in summary['tasks']], summary['tasks'][0]['cpu'], summary['window']),
			(['idle'], None, None))


class GuiServerTest(unittest.TestCase):
	@classmethod
	def setUpClass(cls):
		cls.server = subprocess.Popen([sys.executable, str(SERVER), '--port', '0', '--no-browser'],
			cwd=REPO_ROOT, stdout=subprocess.PIPE, text=True)
		line = cls.server.stdout.readline()
		match = re.search(r'http://127\.0\.0\.1:(\d+)/', line)
		if not match:
			cls.server.kill()
			raise RuntimeError('server did not print its URL: %r' % line)
		cls.base = 'http://127.0.0.1:%s' % match.group(1)

	@classmethod
	def tearDownClass(cls):
		cls.server.terminate()
		cls.server.wait(timeout=10)
		cls.server.stdout.close()

	def request(self, path, body=None):
		data = None if body is None else json.dumps(body).encode()
		req = urllib.request.Request(self.base + path, data=data, headers={'Content-Type': 'application/json'})
		try:
			with urllib.request.urlopen(req, timeout=10) as response:
				return response.status, json.loads(response.read())
		except urllib.error.HTTPError as error:
			return error.code, json.loads(error.read())

	def stream(self, job_id, until=None, timeout=120):
		"""Lines of a job's SSE stream and its end summary. Stops early when until(lines) is true."""
		lines = []
		end = None
		deadline = time.time() + timeout
		with urllib.request.urlopen(self.base + '/api/jobs/%d/stream' % job_id, timeout=timeout) as response:
			event = None
			for raw in response:
				text = raw.decode().rstrip('\n')
				if text.startswith('event: '):
					event = text[len('event: '):]
				elif text.startswith('data: '):
					value = json.loads(text[len('data: '):])
					if event == 'line':
						lines.append(value)
					elif event == 'end':
						end = value
						break
				if (until and until(lines)) or time.time() > deadline:
					break
		return lines, end

	def test_config_matches_sconstruct(self):
		status, config = self.request('/api/config')
		self.assertEqual(status, 200)
		self.assertEqual([t['name'] for t in config['targets']], ['h7-rtos', 'h7-free', 'pc'])
		self.assertIn('pll400', config['options']['CLOCK']['values'])
		self.assertIn('fault_div0', config['options']['DEMO']['values'])
		self.assertEqual(config['options']['LOG_OUT']['values'], ['uart', 'semi', 'swo', 'cdc'])
		self.assertIn('swo', config['actions'])
		self.assertIn('kill-openocd', config['actions'])
		self.assertIn('ping-eth', config['actions'])
		self.assertIn('http-eth', config['actions'])
		self.assertIn('pi-ops-gui', config['actions'])
		self.assertIn('pi-sync', config['actions'])
		self.assertEqual(config['stlink_hosts'], ['local', 'pi'])
		self.assertNotIn('loadsemi', config['actions'])
		listed = subprocess.run(['bash', 'test/run_tests.sh', '--list'], cwd=REPO_ROOT, capture_output=True, text=True)
		self.assertEqual(config['test_suites'], ['all'] + listed.stdout.split())
		self.assertIn('driver', config['test_suites'])
		self.assertEqual(config['options']['BAUD']['values'][-1], '4000000')
		self.assertEqual(config['options']['BAUD']['untested'], ['3000000', '4000000'])
		self.assertEqual(config['options']['BAUD']['default'], '115200')
		self.assertEqual(config['options']['COVERAGE']['values'], ['0', '1'])
		self.assertEqual(config['options']['COVERAGE']['default'], '0')
		self.assertIn('coverage', config['actions'])

	def test_stlink_host_pi_uses_pi_wrappers(self):
		status, job = self.request('/api/jobs', {
			'action': 'load', 'target': 'h7-rtos', 'stlink_host': 'pi',
		})
		self.assertEqual(status, 201, job)
		self.assertIn('pi-load', job['command'])
		self.assertIn('(ST-LINK on Pi)', job['title'])
		self.request('/api/jobs/%d/stop' % job['id'], {})
		status, job = self.request('/api/jobs', {
			'action': 'openocd', 'target': 'h7-rtos', 'stlink_host': 'pi',
		})
		self.assertEqual(status, 201, job)
		self.assertIn('pi-openocd', job['command'])
		self.request('/api/jobs/%d/stop' % job['id'], {})
		status, reply = self.request('/api/jobs', {
			'action': 'semi', 'target': 'h7-rtos', 'stlink_host': 'pi', 'args': '--port - --no-log',
		})
		self.assertEqual(status, 400, reply)

	def test_uart_listens_at_build_baud(self):
		for baud, args, expect in (('921600', '--port - --no-log', 'uart h7-rtos --baud 921600 --port - --no-log'),
				('115200', '--port - --no-log', 'uart h7-rtos --port - --no-log'),
				('921600', '--port - --no-log --baud 9600', 'uart h7-rtos --port - --no-log --baud 9600')):
			status, job = self.request('/api/jobs', {'action': 'uart', 'target': 'h7-rtos', 'baud': baud, 'args': args})
			self.assertEqual(status, 201, job)
			self.assertTrue(job['command'].endswith(expect), job['command'])
			self.stream(job['id'], timeout=30)
		#Rerun takes the BAUD the page shows now; a typed --baud still wins
		status, job = self.request('/api/jobs/%d/rerun' % job['id'], {'baud': '115200'})
		self.assertTrue(job['command'].endswith('uart h7-rtos --port - --no-log --baud 9600'), job['command'])
		self.stream(job['id'], timeout=30)
		status, job = self.request('/api/jobs', {'action': 'uart', 'target': 'h7-rtos', 'baud': '115200',
			'args': '--port - --no-log'})
		self.stream(job['id'], timeout=30)
		status, job = self.request('/api/jobs/%d/rerun' % job['id'], {'baud': '2000000'})
		self.assertEqual(status, 200, job)
		self.assertTrue(job['command'].endswith('uart h7-rtos --baud 2000000 --port - --no-log'), job['command'])
		self.stream(job['id'], timeout=30)
		status, reply = self.request('/api/jobs/%d/rerun' % job['id'], {'baud': '8000000'})
		self.assertEqual(status, 400, reply)

	def test_rejects_bad_requests(self):
		for body in ({'action': 'rm'},
				{'action': 'load', 'target': 'pc'},
				{'action': 'swo', 'target': 'pc'},
				{'action': 'build', 'options': {'LOG_OUT': 'jtag'}},
				{'action': 'run', 'target': 'h7-rtos'},
				{'action': 'load'},
				{'action': 'build', 'options': {'CLOCK': 'turbo'}},
				{'action': 'build', 'options': {'CC': 'evil'}},
				{'action': 'decode', 'target': 'h7-rtos', 'text': 'no dump here'},
				{'action': 'test', 'suite': 'rm -rf'},
				{'action': 'test', 'suite': 'nonexistent'},
				{'action': 'coverage'},
				{'action': 'coverage', 'kind': 'host'},
				{'action': 'coverage', 'kind': 'dump', 'target': 'pc'},
				{'action': 'uart', 'target': 'h7-rtos', 'baud': '12345'},
				{'action': 'build', 'options': {'BAUD': '8000000'}}):
			status, reply = self.request('/api/jobs', body)
			self.assertEqual(status, 400, body)
			self.assertIn('error', reply)

	def test_coverage_status_and_report_job(self):
		status, info = self.request('/api/coverage')
		self.assertEqual(status, 200)
		self.assertIn('pc', info)
		self.assertIn('board', info)
		self.assertIn('gcda_count', info)
		self.assertIn('ready', info['pc'])
		#Command line for board report (may succeed if a prior dump left .gcda)
		status, job = self.request('/api/jobs', {'action': 'coverage', 'kind': 'board'})
		self.assertEqual(status, 201, job)
		self.assertTrue(job['command'].endswith('build.sh coverage board'), job['command'])
		self.assertEqual(job['title'], 'coverage board')
		_, end = self.stream(job['id'], timeout=60)
		self.assertIn(end['state'], ('ok', 'failed'), end)
		#Serve / coverage status when a report exists (stub HTML under the board dir)
		board = REPO_ROOT / 'build' / 'coverage' / 'board'
		board.mkdir(parents=True, exist_ok=True)
		index, summary = board / 'index.html', board / 'summary.txt'
		prev_index = index.read_bytes() if index.is_file() else None
		prev_summary = summary.read_text() if summary.is_file() else None
		index.write_text('<html><body>board coverage</body></html>')
		summary.write_text('lines: 0%\n')
		try:
			status, info = self.request('/api/coverage')
			self.assertEqual(status, 200)
			self.assertTrue(info['board']['ready'])
			self.assertEqual(info['board']['html'], '/coverage/board/index.html')
			self.assertIsNotNone(info['board']['mtime_local'])
			self.assertRegex(info['board']['mtime_local'], r'\d{4}-\d{2}-\d{2} \d{2}:\d{2}:\d{2}')
			with urllib.request.urlopen(self.base + '/coverage/board/index.html', timeout=5) as response:
				self.assertEqual(response.status, 200)
				self.assertIn(b'board coverage', response.read())
			status, missing = self.request('/coverage/board/nope.html')
			self.assertEqual(status, 404, missing)
		finally:
			if prev_index is None:
				index.unlink(missing_ok=True)
			else:
				index.write_bytes(prev_index)
			if prev_summary is None:
				summary.unlink(missing_ok=True)
			else:
				summary.write_text(prev_summary)

	def test_run_one_test_suite(self):
		status, job = self.request('/api/jobs', {'action': 'test', 'suite': 'driver'})
		self.assertEqual(status, 201, job)
		self.assertTrue(job['command'].endswith('build.sh test driver'), job['command'])
		self.assertEqual(job['title'], 'test driver')
		lines, end = self.stream(job['id'])
		self.assertEqual(end['state'], 'ok', '\n'.join(lines))
		self.assertTrue(any('PASS driver' in l for l in lines), '\n'.join(lines))

	def test_decode_from_saved_log(self):
		if not (REPO_ROOT / 'build' / 'scons' / 'h7-rtos' / 'firmware.elf').is_file():
			self.skipTest('h7-rtos not built')
		log_dir = REPO_ROOT / 'build' / 'logs'
		log_dir.mkdir(parents=True, exist_ok=True)
		log = log_dir / 'test_gui_fault.log'
		log.write_text('00:00:01.000 E fault  : HardFault\n00:00:01.000 E fault  : PC=0x08000400 LR=0x08000401\n')
		try:
			status, logs = self.request('/api/logs')
			self.assertEqual(status, 200)
			self.assertIn(log.name, [l['name'] for l in logs])

			status, job = self.request('/api/jobs', {'action': 'decode', 'target': 'h7-rtos', 'log': log.name})
			self.assertEqual(status, 201, job)
			self.assertIn('decode h7-rtos', job['command'])
			lines, end = self.stream(job['id'])
			self.assertEqual(end['state'], 'ok', '\n'.join(lines))
			self.assertTrue(any(l.startswith('ELF:') for l in lines), '\n'.join(lines))
		finally:
			log.unlink()

		for name in ('../../SConstruct', '/etc/passwd', 'missing.log'):
			status, _ = self.request('/api/jobs', {'action': 'decode', 'target': 'h7-rtos', 'log': name})
			self.assertEqual(status, 400, name)

	def test_clear_keeps_job_running(self):
		status, job = self.request('/api/jobs', {'action': 'run', 'target': 'pc'})
		self.assertEqual(status, 201)
		lines, _ = self.stream(job['id'], until=lambda ls: any('boot' in l for l in ls), timeout=30)
		self.assertTrue(any('boot' in l for l in lines))
		status, summary = self.request('/api/jobs/%d/clear' % job['id'], {})
		self.assertEqual((status, summary['state']), (200, 'running'))
		#A new stream starts after the cleared lines, so the boot banner is gone
		lines, _ = self.stream(job['id'], until=lambda ls: len(ls) >= 2, timeout=30)
		self.assertTrue(lines)
		self.assertFalse(any('boot' in l for l in lines), '\n'.join(lines))
		self.request('/api/jobs/%d/stop' % job['id'], {})
		self.stream(job['id'], timeout=15)

	def test_rerun_finished_job(self):
		status, job = self.request('/api/jobs', {'action': 'run', 'target': 'pc'})
		self.assertEqual(status, 201)
		self.stream(job['id'], until=lambda ls: any('boot' in l for l in ls), timeout=30)
		#Still running: rerun is refused
		status, reply = self.request('/api/jobs/%d/rerun' % job['id'], {})
		self.assertEqual(status, 400, reply)
		self.request('/api/jobs/%d/stop' % job['id'], {})
		_, end = self.stream(job['id'], timeout=15)
		self.assertEqual(end['state'], 'stopped')

		status, summary = self.request('/api/jobs/%d/rerun' % job['id'], {})
		self.assertEqual((status, summary['id'], summary['state']), (200, job['id'], 'running'))
		self.assertIsNone(summary['exit_code'])
		#The same tab starts again from an empty output: one boot banner, not two
		lines, _ = self.stream(job['id'], until=lambda ls: any('boot' in l for l in ls), timeout=30)
		self.assertEqual(sum('build=' in l for l in lines), 1, '\n'.join(lines))
		self.request('/api/jobs/%d/stop' % job['id'], {})
		self.stream(job['id'], timeout=15)
		self.request('/api/jobs/%d/remove' % job['id'], {})

	def test_static_page(self):
		with urllib.request.urlopen(self.base + '/', timeout=10) as response:
			self.assertIn(b'<script src="app.js">', response.read())
		status, _ = self.request('/../SConstruct')
		self.assertEqual(status, 404)

	def test_build_then_run_and_stop_pc(self):
		status, job = self.request('/api/jobs', {'action': 'build', 'target': 'pc', 'options': {'LOG': 'dbg'}})
		self.assertEqual(status, 201)
		self.assertTrue(job['command'].endswith('build.sh pc'), job['command'])
		lines, end = self.stream(job['id'])
		self.assertEqual(end and end['state'], 'ok', '\n'.join(lines))
		self.assertTrue(any('Up to date' in l or 'rebuilt' in l for l in lines), '\n'.join(lines))
		self.assertFalse(job['input'])
		status, _ = self.request('/api/jobs/%d/input' % job['id'], {'text': 'x'})
		self.assertEqual(status, 400, 'a build takes no input')

		status, job = self.request('/api/jobs', {'action': 'run', 'target': 'pc'})
		self.assertEqual(status, 201)
		lines, _ = self.stream(job['id'], until=lambda ls: any('rx' in l and 'got' in l for l in ls), timeout=30)
		self.assertTrue(any('boot' in l for l in lines), '\n'.join(lines))
		self.assertIn('\x1b[', ''.join(lines), 'colours should survive the pseudo-terminal')
		self.assertTrue(job['input'])

		#Typed input reaches the firmware's stdin exactly as sent, and the shell answers
		answer = re.compile(r'shell +: blue on\s*$')
		def strip(ls):
			return [re.sub(r'\x1b\[[0-9;]*m', '', l) for l in ls]
		status, reply = self.request('/api/jobs/%d/input' % job['id'], {'text': 'led blue on\n'})
		self.assertEqual(status, 200, reply)
		lines, _ = self.stream(job['id'], until=lambda ls: any(answer.search(l) for l in strip(ls)), timeout=15)
		self.assertTrue(any('sent "led blue on\\n"' in l for l in lines), '\n'.join(lines))
		plain = strip(lines)
		self.assertTrue(any(re.search(r'shell +: > led blue on\s*$', l) for l in plain), '\n'.join(plain))
		self.assertTrue(any(answer.search(l) for l in plain), '\n'.join(plain))
		#The tasks command fills the job's task table
		status, reply = self.request('/api/jobs/%d/input' % job['id'], {'text': 'tasks\n'})
		self.assertEqual(status, 200, reply)
		self.stream(job['id'], until=lambda ls: any('cpu since the start' in l for l in ls), timeout=15)
		status, table = self.request('/api/jobs/%d/tasks' % job['id'])
		self.assertEqual(status, 200)
		self.assertEqual(table['window'], 'cpu since the start')
		self.assertIn('console', [t['name'] for t in table['tasks']])
		for body in ({'text': ''}, {'text': 7}, {}, {'text': 'x' * 5000}):
			status, _ = self.request('/api/jobs/%d/input' % job['id'], body)
			self.assertEqual(status, 400, body)

		status, _ = self.request('/api/jobs/%d/stop' % job['id'], {})
		self.assertEqual(status, 200)
		_, end = self.stream(job['id'], timeout=15)
		self.assertIsNotNone(end)
		self.assertEqual(end['state'], 'stopped')

		status, reply = self.request('/api/jobs/%d/remove' % job['id'], {})
		self.assertEqual((status, reply), (200, {'removed': True}))


if __name__ == '__main__':
	unittest.main()
