'use strict';
//Pi ops GUI — PC-GUI-like tabs/ANSI/shell/task table. Shell + tasks only on the UART tab.

const LOG_LINE = /^\d\d:\d\d:\d\d\.\d{3} ([EWID]) /;
const LOG_FULL = /^(\d\d:\d\d:\d\d\.\d{3}) [EWID] (\w+) *: (.*?)\s*$/;
const TASK_ROW = /^(\S+) +(\d+) +(\S+) +(\d+\.\d%|<0\.1%|-) +(.*)$/;
const STACK_USE = /(\S+) (\d+)\/(\d+) \((\d+)%\)/g;
const $ = (id) => document.getElementById(id);

const jobs = new Map();
let selected = null;
let uartEs = null;
let autoRefreshTimer = null;

async function api(path, body) {
	const opts = body === undefined ? {} : {
		method: 'POST', headers: {'Content-Type': 'application/json'}, body: JSON.stringify(body)};
	const response = await fetch(path, opts);
	const value = await response.json();
	if (!response.ok) throw new Error(value.error || response.statusText);
	return value;
}

function showError(message) {
	const box = $('error');
	box.textContent = message || '';
	box.hidden = !message;
}

function escapeHtml(text) {
	return text.replace(/[&<>]/g, (c) => ({'&': '&amp;', '<': '&lt;', '>': '&gt;'}[c]));
}

function ansiToHtml(line) {
	let html = '';
	let style = {bold: false, fg: null, bg: null};
	const parts = line.replace(/\x1b\[[0-9;?]*[A-Za-ln-z]/g, '').split(/\x1b\[([0-9;]*)m/);
	for (let i = 0; i < parts.length; i++) {
		if (i % 2 === 1) {
			for (const code of (parts[i] || '0').split(';').map(Number)) {
				if (code === 0) style = {bold: false, fg: null, bg: null};
				else if (code === 1) style.bold = true;
				else if (code === 22) style.bold = false;
				else if ((code >= 30 && code <= 37) || (code >= 90 && code <= 97)) style.fg = code;
				else if (code === 39) style.fg = null;
				else if ((code >= 40 && code <= 47) || (code >= 100 && code <= 107)) style.bg = code;
				else if (code === 49) style.bg = null;
			}
			continue;
		}
		if (!parts[i]) continue;
		const classes = [];
		if (style.bold) classes.push('b');
		if (style.fg !== null) classes.push('f' + style.fg);
		if (style.bg !== null) classes.push('g' + style.bg);
		const text = escapeHtml(parts[i]);
		html += classes.length ? `<span class="${classes.join(' ')}">${text}</span>` : text;
	}
	return html;
}

function hostStampNow() {
	const d = new Date();
	const p = (n, w = 2) => String(n).padStart(w, '0');
	return `${p(d.getHours())}:${p(d.getMinutes())}:${p(d.getSeconds())}.${p(d.getMilliseconds(), 3)}`;
}

function makeLine(raw) {
	const text = raw.replace(/\x1b\[[0-9;?]*[A-Za-z]/g, '');
	const match = LOG_LINE.exec(text);
	return {html: ansiToHtml(raw), text, level: match ? match[1] : null, stamp: hostStampNow()};
}

function lineVisible(line) {
	if (line.level) {
		const box = document.querySelector(`[data-level="${line.level}"]`);
		if (box && !box.checked) return false;
	}
	const filter = $('filter').value.trim().toLowerCase();
	return !filter || line.text.toLowerCase().includes(filter);
}

function lineDisplayHtml(line) {
	if (!$('pc-time').checked) return line.html;
	return `<span class="pc-time">[${escapeHtml(line.stamp)}] </span>${line.html}`;
}

/** Shell / task UI only for a live UART tab (not Ping / HTTP / Watch). */
function isUartTab(job) {
	return Boolean(job && job.id === 'uart' && job.input);
}

function ensureJob(id, title, command, {longRunning = false, input = false} = {}) {
	if (!jobs.has(id)) {
		jobs.set(id, {
			id, title, command,
			state: longRunning ? 'running' : 'ok',
			lines: [], input: Boolean(input), longRunning: Boolean(longRunning),
			tasks: null, tasksPending: null,
		});
	}
	const job = jobs.get(id);
	job.command = command;
	job.input = Boolean(input);
	job.longRunning = Boolean(longRunning);
	renderTabs();
	selectJob(id);
	return job;
}

function appendLines(id, texts) {
	const job = jobs.get(id);
	if (!job) return;
	for (const t of texts) {
		const line = makeLine(t);
		job.lines.push(line);
		if (id === 'uart') ingestTaskLine(job, line.text);
	}
	if (selected === id) {
		renderOutput();
		if (id === 'uart') renderTasks(job.tasks);
	}
}

function setJobState(id, state) {
	const job = jobs.get(id);
	if (!job) return;
	job.state = state;
	renderTabs();
	if (selected === id) updateChrome(job);
}

function renderTabs() {
	const nav = $('tabs');
	nav.innerHTML = '';
	for (const job of jobs.values()) {
		const tab = document.createElement('div');
		tab.className = 'tab ' + job.state + (job.id === selected ? ' selected' : '');
		const name = document.createElement('button');
		name.className = 'tab-name';
		name.textContent = job.title;
		name.onclick = () => selectJob(job.id);
		tab.appendChild(name);
		nav.appendChild(tab);
	}
	$('empty').hidden = jobs.size > 0;
}

function updateChrome(job) {
	$('job-command').textContent = job.command;
	$('job-state').textContent = job.state;
	$('job-state').className = job.state;
	const uart = isUartTab(job) && job.state === 'running';
	$('input-bar').hidden = !uart;
	$('command-bar').hidden = !uart;
	$('task-panel').hidden = !isUartTab(job);
	$('tasks-refresh').disabled = !uart;
	if ($('stop')) $('stop').disabled = job.state !== 'running';
	if ($('close')) $('close').disabled = job.state === 'running';
}

function selectJob(id) {
	selected = id;
	const job = jobs.get(id);
	$('job-view').hidden = !job;
	if (!job) return;
	updateChrome(job);
	renderTabs();
	renderOutput();
	renderTasks(isUartTab(job) ? job.tasks : null);
	startAutoRefresh();
}

function renderOutput() {
	const job = jobs.get(selected);
	const out = $('output');
	if (!job) return;
	const atBottom = out.scrollHeight - out.scrollTop - out.clientHeight < 40;
	out.innerHTML = job.lines.filter(lineVisible).map((l) => lineDisplayHtml(l) + '\n').join('');
	if ($('follow').checked && atBottom) out.scrollTop = out.scrollHeight;
}

// --- task table (parse shell/stack lines, same idea as PC GUI server TaskTracker) ---

function ingestTaskLine(job, text) {
	const m = LOG_FULL.exec(text);
	if (!m) return;
	const [, timeText, tag, body] = m;
	if (tag === 'boot' && body.startsWith('reset cause')) {
		job.tasks = null;
		job.tasksPending = null;
		return;
	}
	if (tag === 'shell') {
		if (body.split(/\s+/).slice(0, 3).join(' ') === 'task pri state') {
			job.tasksPending = [];
			return;
		}
		if (!job.tasksPending) return;
		const row = TASK_ROW.exec(body);
		if (row) {
			const [, name, priority, state, cpu, stack] = row;
			let stack_used = null, stack_size = null, stack_percent = null;
			const sm = /^(\d+)\/(\d+)/.exec(stack);
			if (sm) {
				stack_used = Number(sm[1]);
				stack_size = Number(sm[2]);
				stack_percent = stack_size ? Math.round(100 * stack_used / stack_size) : null;
			}
			let cpu_num = null;
			if (cpu === '<0.1%') cpu_num = 0.05;
			else if (cpu.endsWith('%')) cpu_num = parseFloat(cpu);
			job.tasksPending.push({
				name, priority: Number(priority), state, cpu: cpu_num, cpu_text: cpu,
				stack_used, stack_size, stack_percent,
			});
			return;
		}
		if (body.startsWith('cpu since') || body.startsWith('cpu over')) {
			job.tasks = {updated: timeText, window: body, tasks: job.tasksPending};
			job.tasksPending = null;
		}
		return;
	}
	if (tag === 'stack' && job.tasks) {
		STACK_USE.lastIndex = 0;
		let sm;
		while ((sm = STACK_USE.exec(body))) {
			const t = job.tasks.tasks.find((x) => x.name === sm[1]);
			if (t) {
				t.stack_used = Number(sm[2]);
				t.stack_size = Number(sm[3]);
				t.stack_percent = Number(sm[4]);
			}
		}
		job.tasks.updated = timeText;
	}
}

function bar(percent, text, colour) {
	if (percent === null || percent === undefined) return '<span class="bar none"><em>-</em></span>';
	const width = Math.max(0, Math.min(100, percent));
	return `<span class="bar"><span class="${colour}" style="width:${width}%"></span><em>${escapeHtml(text)}</em></span>`;
}

function stackColour(percent) {
	return percent >= 75 ? 'fail' : percent >= 50 ? 'warn' : 'ok';
}

function renderTasks(table) {
	const tasks = table ? table.tasks : [];
	$('task-table').hidden = !tasks.length;
	$('tasks-empty').hidden = tasks.length > 0;
	$('tasks-updated').textContent = table && table.updated ?
		`at ${table.updated}${table.window ? ', ' + table.window : ''}` : '';
	$('task-table').tBodies[0].innerHTML = tasks.map((t) => {
		const stack = t.stack_size ? `${t.stack_used}/${t.stack_size} (${t.stack_percent}%)` : null;
		return `<tr><td>${escapeHtml(t.name)}</td><td class="number">${t.priority ?? '-'}</td>` +
			`<td><span class="state ${t.state || ''}">${escapeHtml(t.state || '-')}</span></td>` +
			`<td>${bar(t.cpu, t.cpu_text || '-', '')}</td>` +
			`<td>${bar(stack ? t.stack_percent : null, stack, stack ? stackColour(t.stack_percent) : '')}</td></tr>`;
	}).join('');
}

function startAutoRefresh() {
	clearInterval(autoRefreshTimer);
	autoRefreshTimer = null;
	if (!$('tasks-auto').checked) return;
	autoRefreshTimer = setInterval(() => {
		const job = jobs.get(selected);
		if (isUartTab(job) && job.state === 'running') sendText('tasks');
	}, Number($('tasks-interval').value));
}

function fillBaudSelect(rates, def, saved) {
	const el = $('uart-baud');
	if (!el) return;
	el.innerHTML = '';
	for (const b of rates) el.add(new Option(b, b));
	const pick = saved && rates.includes(saved) ? saved : def;
	el.value = pick;
}

function fillImageSelect(images, keep) {
	const el = $('load-image');
	if (!el) return;
	const prev = keep || el.value;
	el.innerHTML = '';
	if (!images.length) {
		el.add(new Option('(none — Sync images on PC)', ''));
		el.disabled = true;
		return;
	}
	el.disabled = false;
	for (const img of images) {
		const when = new Date(img.mtime * 1000).toLocaleString();
		el.add(new Option(`${img.id}  (${img.size} B, ${when})`, img.id));
	}
	if (prev && [...el.options].some((o) => o.value === prev)) el.value = prev;
}

let consolePortsCache = [];

function consoleKind() {
	return ($('uart-console-kind') && $('uart-console-kind').value) || 'stlink';
}

function resolveConsolePort(kind) {
	const hit = (consolePortsCache || []).find((p) => p.kind === (kind || consoleKind()));
	if (hit) return hit.path;
	return (kind || consoleKind()) === 'cdc' ? '/dev/ttyACM1' : '/dev/ttyACM0';
}

function updateConsoleHint() {
	const hint = $('uart-console-hint');
	if (!hint) return;
	const kind = consoleKind();
	const path = resolveConsolePort(kind);
	const found = (consolePortsCache || []).some((p) => p.kind === kind);
	hint.textContent = found
		? `Opens ${path}. Firmware LOG_OUT must be ${kind === 'cdc' ? 'cdc' : 'uart'} for shell here.`
		: `No ${kind} device yet — using ${path}. Plug cables / click ↻ ports.`;
}

async function refreshPorts() {
	try {
		const r = await api('/api/serial/ports');
		consolePortsCache = r.ports || [];
		showError('');
	} catch (e) {
		consolePortsCache = [];
		showError(String(e.message || e));
	}
	updateConsoleHint();
}

function selectedUartPort() {
	return resolveConsolePort(consoleKind());
}

async function refreshMeta() {
	const s = await api('/api/status');
	$('meta').textContent =
		`${s.nucleo_ip} · ${s.uart_port}@${s.baud}` +
		(s.uart_open ? ' · uart open' : '') +
		(s.images && s.images.length ? ` · ${s.images.length} image(s)` : ' · no images');
	$('btn-browser').href = `http://${s.nucleo_ip}/`;
	const baudEl = $('uart-baud');
	if (baudEl && !baudEl.options.length) {
		fillBaudSelect(s.baud_rates || ['115200'], s.baud_default || '115200',
			localStorage.getItem('pi-uart-baud'));
	}
	fillImageSelect(s.images || []);
	await refreshPorts();
	return s;
}

async function runOneShot(id, title, command, path, body = {}) {
	const job = ensureJob(id, title, command, {longRunning: false, input: false});
	job.lines = [];
	setJobState(id, 'running');
	renderOutput();
	try {
		const r = await api(path, body);
		const text = (r.output || '').replace(/\r\n/g, '\n');
		appendLines(id, text ? text.split('\n') : ['(no output)']);
		setJobState(id, r.ok ? 'ok' : 'failed');
	} catch (e) {
		appendLines(id, [String(e.message || e)]);
		setJobState(id, 'failed');
		showError(String(e.message || e));
	}
}

$('btn-ping').onclick = () =>
	runOneShot('ping', 'Ping .61', 'ping -c 3 -W 2 192.168.1.61', '/api/ping');
$('btn-http').onclick = () =>
	runOneShot('http', 'HTTP GET /', 'curl http://192.168.1.61/', '/api/http');
$('btn-openocd').onclick = () =>
	runOneShot('openocd', 'OpenOCD', 'openocd bindto 0.0.0.0 :3333', '/api/openocd');
$('btn-kill-openocd').onclick = () =>
	runOneShot('kill-openocd', 'Kill OpenOCD', 'killall openocd', '/api/kill-openocd');
$('btn-refresh-images').onclick = () => refreshMeta();
$('btn-load').onclick = async () => {
	const id = $('load-image').value;
	if (!id) {
		showError('No image — on PC: Sync images → Pi');
		return;
	}
	await runOneShot('load', 'Load ' + id, 'openocd program images/' + id + '.elf', '/api/load', {image: id});
	await refreshMeta();
};

$('btn-watch').onclick = async () => {
	const job = ensureJob('watch', 'Watch log', 'tail ~/bench_watch.log', {longRunning: false, input: false});
	job.lines = [];
	setJobState('watch', 'running');
	try {
		const r = await api('/api/watch?n=80');
		if (r.missing) {
			appendLines('watch', ['(no ~/bench_watch.log — run ./build.sh pi-smoke install)']);
			setJobState('watch', 'failed');
		} else {
			appendLines('watch', r.lines.length ? r.lines : ['(empty)']);
			setJobState('watch', 'ok');
		}
	} catch (e) {
		appendLines('watch', [String(e)]);
		setJobState('watch', 'failed');
	}
};

async function openUart() {
	showError('');
	const port = selectedUartPort();
	const baud = Number(($('uart-baud') && $('uart-baud').value) || 115200);
	localStorage.setItem('pi-uart-baud', String(baud));
	localStorage.setItem('pi-uart-console-kind', consoleKind());
	localStorage.setItem('pi-uart-port', port);
	const r = await api('/api/uart/open', {port, baud});
	if (!r.ok) {
		const msg = r.error || 'UART open failed';
		showError(msg);
		ensureJob('uart', 'UART', `uart ${port} ${baud}`, {longRunning: false, input: false});
		appendLines('uart', [
			`[uart error] ${msg}`,
			'Usually: another holder of the port (PC GUI UART with ST-LINK=Pi), or OpenOCD just re-enumerated ACM — Stop UART / Kill OpenOCD, wait 1s, try again.',
		]);
		setJobState('uart', 'failed');
		return;
	}
	ensureJob('uart', 'UART', `uart ${port} ${baud}`, {longRunning: true, input: true});
	setJobState('uart', 'running');
	if (uartEs) uartEs.close();
	uartEs = new EventSource('/api/uart/stream');
	uartEs.addEventListener('line', (ev) => {
		const {line} = JSON.parse(ev.data);
		appendLines('uart', [line]);
	});
	await refreshMeta();
}

$('btn-uart').onclick = () => openUart();
if ($('btn-refresh-ports')) {
	$('btn-refresh-ports').onclick = () => refreshPorts();
}
const kindEl = $('uart-console-kind');
if (kindEl) {
	const saved = localStorage.getItem('pi-uart-console-kind');
	if (saved === 'cdc' || saved === 'stlink') kindEl.value = saved;
	kindEl.onchange = () => {
		localStorage.setItem('pi-uart-console-kind', kindEl.value);
		updateConsoleHint();
	};
}

async function stopUart() {
	await api('/api/uart/close', {});
	if (uartEs) { uartEs.close(); uartEs = null; }
	if (jobs.has('uart')) setJobState('uart', 'ok');
	const job = jobs.get(selected);
	if (job) updateChrome(job);
	await refreshMeta();
	startAutoRefresh();
}

$('stop').onclick = async () => {
	const job = jobs.get(selected);
	if (!job || job.state !== 'running') return;
	if (job.id === 'uart') await stopUart();
};

$('close').onclick = () => {
	const job = jobs.get(selected);
	if (!job || job.state === 'running') return;
	jobs.delete(job.id);
	selected = jobs.size ? [...jobs.keys()].pop() : null;
	renderTabs();
	if (selected) selectJob(selected);
	else {
		$('job-view').hidden = true;
		$('empty').hidden = false;
	}
};

async function sendText(text) {
	if (!text) return;
	const job = jobs.get('uart');
	if (!isUartTab(job) || job.state !== 'running') {
		showError('Open UART first');
		return;
	}
	const ending = $('line-ending').value;
	const r = await api('/api/uart/send', {text, ending});
	if (!r.ok) showError(r.error || 'send failed');
}

$('send').onclick = () => {
	const input = $('send-text');
	const text = input.value;
	input.value = '';
	sendText(text);
};
$('send-text').addEventListener('keydown', (e) => {
	if (e.key === 'Enter') {
		e.preventDefault();
		$('send').click();
	}
});

function confirmed(button) {
	if (button.classList.contains('armed')) {
		button.classList.remove('armed');
		button.textContent = button.dataset.label || button.textContent.replace(/^click again:\s*/i, '');
		return true;
	}
	button.dataset.label = button.textContent;
	button.classList.add('armed');
	button.textContent = 'click again';
	setTimeout(() => {
		if (button.classList.contains('armed')) {
			button.classList.remove('armed');
			button.textContent = button.dataset.label;
		}
	}, 3000);
	return false;
}

document.querySelectorAll('#command-bar [data-command]').forEach((btn) => {
	btn.onclick = () => {
		if (btn.dataset.confirm && !confirmed(btn)) return;
		sendText(btn.dataset.command);
	};
});
document.querySelectorAll('#command-bar [data-led]').forEach((btn) => {
	btn.onclick = () => sendText(`led ${$('led-colour').value} ${btn.dataset.led}`);
});
if ($('fault')) {
	$('fault').onclick = () => {
		if (confirmed($('fault'))) sendText(`fault ${$('fault-kind').value}`);
	};
}

$('tasks-refresh').onclick = () => sendText('tasks');
(() => {
	const panel = $('task-panel');
	const setCollapsed = (collapsed) => {
		panel.classList.toggle('collapsed', collapsed);
		$('tasks-toggle').innerHTML = (collapsed ? '&#x25B8;' : '&#x25BE;') + ' tasks';
	};
	setCollapsed(Boolean(localStorage.getItem('ops-tasks-collapsed')));
	$('tasks-toggle').onclick = () => {
		const c = !panel.classList.contains('collapsed');
		setCollapsed(c);
		localStorage.setItem('ops-tasks-collapsed', c ? '1' : '');
	};
	$('tasks-auto').checked = Boolean(localStorage.getItem('ops-tasks-auto'));
	$('tasks-interval').value = localStorage.getItem('ops-tasks-interval') || '5000';
	$('tasks-auto').onchange = () => {
		localStorage.setItem('ops-tasks-auto', $('tasks-auto').checked ? '1' : '');
		startAutoRefresh();
	};
	$('tasks-interval').onchange = () => {
		localStorage.setItem('ops-tasks-interval', $('tasks-interval').value);
		startAutoRefresh();
	};
})();

$('clear').onclick = () => {
	const job = jobs.get(selected);
	if (!job) return;
	job.lines = [];
	if (job.id === 'uart') { job.tasks = null; renderTasks(null); }
	renderOutput();
};
$('save').onclick = () => {
	const job = jobs.get(selected);
	if (!job) return;
	const blob = new Blob([job.lines.map((l) => l.text).join('\n') + '\n'], {type: 'text/plain'});
	const a = document.createElement('a');
	a.href = URL.createObjectURL(blob);
	a.download = `${job.title.replace(/\s+/g, '_')}.txt`;
	a.click();
	URL.revokeObjectURL(a.href);
};

['filter', 'follow', 'pc-time'].forEach((id) => {
	$(id).addEventListener('input', renderOutput);
	$(id).addEventListener('change', renderOutput);
});
document.querySelectorAll('[data-level]').forEach((el) => el.addEventListener('change', renderOutput));

(() => {
	const handle = $('aside-resize');
	const aside = $('aside');
	let dragging = false;
	handle.addEventListener('mousedown', () => { dragging = true; handle.classList.add('dragging'); });
	window.addEventListener('mouseup', () => { dragging = false; handle.classList.remove('dragging'); });
	window.addEventListener('mousemove', (e) => {
		if (!dragging) return;
		const w = Math.min(480, Math.max(220, e.clientX));
		aside.style.width = w + 'px';
		document.documentElement.style.setProperty('--aside-width', w + 'px');
	});
})();

refreshMeta().catch((e) => showError(String(e)));
