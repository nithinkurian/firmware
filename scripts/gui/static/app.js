'use strict';
//Page logic: builds the controls from /api/config, starts jobs, shows their output.
//Each job's output arrives over Server-Sent Events and is kept here, so switching tabs or
//changing the filter only redraws from memory.

const MAX_LINES = 20000;
const LOG_LINE = /^\d\d:\d\d:\d\d\.\d{3} ([EWID]) /;	//time, level letter (log.h layout)

let config = null;
const jobs = new Map();	//id -> {summary, lines: [{html, text, level}], source}
let selected = null;

const $ = (id) => document.getElementById(id);

async function api(path, body) {
	const response = await fetch(path, body === undefined ? {} : {
		method: 'POST', headers: {'Content-Type': 'application/json'}, body: JSON.stringify(body)});
	const value = await response.json();
	if (!response.ok) {
		throw new Error(value.error || response.statusText);
	}
	return value;
}

function showError(message) {
	const box = $('error');
	box.textContent = message;
	box.hidden = !message;
}

//ANSI colours (SGR "ESC[...m") to spans; other escape sequences are dropped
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

function pcTimeOn() {
	return Boolean($('pc-time') && $('pc-time').checked);
}

function lineDisplayHtml(line) {
	if (!pcTimeOn() || !line.stamp) return line.html;
	return `<span class="pc-time">[${escapeHtml(line.stamp)}] </span>${line.html}`;
}

function lineSaveText(line) {
	if (!pcTimeOn() || !line.stamp) return line.text;
	return `[${line.stamp}] ${line.text}`;
}

function makeLine(raw) {
	const text = raw.replace(/\x1b\[[0-9;?]*[A-Za-z]/g, '');
	const match = LOG_LINE.exec(text);
	return {html: ansiToHtml(raw), text, level: match ? match[1] : null, stamp: hostStampNow()};
}

//Filters from the toolbar: text (case-insensitive) and level letters
function lineVisible(line) {
	if (line.level && !document.querySelector(`[data-level="${line.level}"]`).checked) return false;
	const filter = $('filter').value.trim().toLowerCase();
	return !filter || line.text.toLowerCase().includes(filter);
}

function renderOutput() {
	const job = jobs.get(selected);
	const out = $('output');
	if (!job) return;
	out.innerHTML = job.lines.filter(lineVisible).map(lineDisplayHtml).join('\n');
	if ($('follow').checked) out.scrollTop = out.scrollHeight;
}

function appendLines(job, lines) {
	job.lines.push(...lines);
	let dropped = false;
	if (job.lines.length > MAX_LINES) {
		job.lines.splice(0, job.lines.length - MAX_LINES);
		dropped = true;
	}
	if (job.summary.id !== selected) return;
	if (dropped) {
		renderOutput();
		return;
	}
	const visible = lines.filter(lineVisible);
	if (!visible.length) return;
	const out = $('output');
	out.insertAdjacentHTML('beforeend', (out.innerHTML ? '\n' : '') + visible.map(lineDisplayHtml).join('\n'));
	if ($('follow').checked) out.scrollTop = out.scrollHeight;
}

//Lines are batched per animation frame: a fast build prints hundreds per second
function openStream(job) {
	const source = new EventSource(`/api/jobs/${job.summary.id}/stream`);
	let batch = [];
	let scheduled = false;
	const flush = () => {
		scheduled = false;
		appendLines(job, batch);
		batch = [];
	};
	source.addEventListener('line', (event) => {
		batch.push(makeLine(JSON.parse(event.data)));
		if (!scheduled) {
			scheduled = true;
			requestAnimationFrame(flush);
		}
	});
	source.addEventListener('end', (event) => {
		source.close();
		flush();
		job.summary = JSON.parse(event.data);
		if (job.closeWhenDone) {
			closeTab(job.summary.id);
		} else {
			renderTabs();
		}
		refreshLogs();	//uart, semi and swo have just closed their log file
		if (job.refreshCoverage) refreshCoverage();
	});
	//The stream restarts from the first line, so a reconnect starts with an empty list
	source.onerror = () => {
		source.close();
		if (job.summary.state !== 'running' || !jobs.has(job.summary.id)) return;
		setTimeout(() => {
			job.lines = [];
			if (job.summary.id === selected) renderOutput();
			openStream(job);
		}, 1000);
	};
	job.source = source;
}

function addJob(summary) {
	const job = {summary, lines: [], source: null, closeWhenDone: false, closeArmed: null};
	jobs.set(summary.id, job);
	openStream(job);
	return job;
}

const STATE_TEXT = {running: 'running', ok: 'done', failed: 'failed', stopped: 'stopped'};

function renderTabs() {
	const tabs = $('tabs');
	tabs.innerHTML = '';
	for (const job of jobs.values()) {
		const s = job.summary;
		const tab = document.createElement('span');
		tab.className = `tab ${s.state}` + (s.id === selected ? ' selected' : '');
		const name = document.createElement('button');
		name.className = 'tab-name';
		name.textContent = s.title;
		name.title = s.command;
		name.onclick = () => select(s.id);
		const close = document.createElement('button');
		close.className = 'tab-close' + (job.closeArmed ? ' armed' : '');
		close.textContent = job.closeArmed ? 'stop? \u00d7' : '\u00d7';
		close.title = s.state !== 'running' ? 'close this tab' : job.closeArmed ?
			'click again to stop the command and close this tab' : 'stop the command and close this tab (click twice)';
		close.onclick = () => closeOrStop(job);
		tab.append(name, close);
		tabs.appendChild(tab);
	}
	const job = jobs.get(selected);
	$('job-view').hidden = !job;
	$('empty').hidden = jobs.size > 0;
	if (job) {
		const s = job.summary;
		$('job-command').textContent = s.command;
		$('job-state').textContent = STATE_TEXT[s.state] + (s.exit_code !== null && s.state !== 'ok' ? ` (exit ${s.exit_code})` : '');
		$('job-state').className = s.state;
		$('stop').disabled = s.state !== 'running';
		$('rerun').disabled = s.state === 'running';
		$('close').disabled = s.state === 'running';
		$('input-bar').hidden = !(s.input && s.state === 'running');
		$('command-bar').hidden = $('input-bar').hidden;
		$('task-panel').hidden = !s.input;
		$('tasks-refresh').disabled = s.state !== 'running';
	}
}

function select(id) {
	selected = id;
	renderTabs();
	renderOutput();
	renderTasks(null);
	pollTasks();
}

//Task panel ---------------------------------------------------------------------------------------
//The server reads the table from the output (the shell's tasks command, the status stack line);
//the page asks it for the table and draws it. Only Refresh and auto refresh send anything.

const TASKS_POLL_MS = 1000;
let autoRefreshTimer = null;

function bar(percent, text, colour) {
	if (percent === null || percent === undefined) return '<span class="bar none"><em>-</em></span>';
	const width = Math.max(0, Math.min(100, percent));
	return `<span class="bar"><span class="${colour}" style="width:${width}%"></span><em>${escapeHtml(text)}</em></span>`;
}

function stackColour(percent) {
	return percent >= 75 ? 'fail' : percent >= 50 ? 'warn' : 'ok';
}

//table: the server's {updated, window, tasks}, or null to show nothing until the next poll
function renderTasks(table) {
	const tasks = table ? table.tasks : [];
	$('task-table').hidden = !tasks.length;
	$('tasks-empty').hidden = tasks.length > 0;
	$('tasks-updated').textContent = table && table.updated ?
		`at ${table.updated}${table.window ? ', ' + table.window : ''}` : '';
	$('task-table').tBodies[0].innerHTML = tasks.map((t) => {
		const state = t.state || '-';
		const stack = t.stack_size ? `${t.stack_used}/${t.stack_size} (${t.stack_percent}%)` : null;
		return `<tr><td>${escapeHtml(t.name)}</td><td class="number">${t.priority ?? '-'}</td>` +
			`<td><span class="state ${t.state || ''}">${escapeHtml(state)}</span></td>` +
			`<td>${bar(t.cpu, t.cpu_text || '-', '')}</td>` +
			`<td>${bar(stack ? t.stack_percent : null, stack, stack ? stackColour(t.stack_percent) : '')}</td></tr>`;
	}).join('');
}

async function pollTasks() {
	const job = jobs.get(selected);
	if (!job || !job.summary.input || $('task-panel').classList.contains('collapsed')) return;
	let table;
	try {
		table = await api(`/api/jobs/${job.summary.id}/tasks`);
	} catch (error) {
		//The job was just removed (the next poll looks at the new selection), or the server
		//predates the endpoint: the page is read again on reload, server.py only on restart
		if (job.summary.id === selected && jobs.has(job.summary.id)) {
			$('tasks-empty').textContent = `No task table: ${error.message}. If the server was started before ` +
				'the task panel was added, restart ./build.sh gui.';
		}
		return;
	}
	if (job.summary.id === selected) {
		$('tasks-empty').textContent = 'No task table yet: press Refresh (it sends the shell\'s tasks command).';
		renderTasks(table);
	}
}

function startAutoRefresh() {
	clearInterval(autoRefreshTimer);
	autoRefreshTimer = null;
	if (!$('tasks-auto').checked) return;
	autoRefreshTimer = setInterval(() => {
		const job = jobs.get(selected);
		if (job && job.summary.input && job.summary.state === 'running') sendCommand('tasks');
	}, Number($('tasks-interval').value));
}

function wireTaskPanel() {
	const panel = $('task-panel');
	const setCollapsed = (collapsed) => {
		panel.classList.toggle('collapsed', collapsed);
		$('tasks-toggle').innerHTML = (collapsed ? '&#x25B8;' : '&#x25BE;') + ' tasks';
		localStorage.setItem('tasks-collapsed', collapsed ? '1' : '');
	};
	setCollapsed(Boolean(localStorage.getItem('tasks-collapsed')));
	$('tasks-toggle').onclick = () => {
		setCollapsed(!panel.classList.contains('collapsed'));
		pollTasks();
	};
	$('tasks-refresh').onclick = () => sendCommand('tasks');
	$('tasks-interval').value = localStorage.getItem('tasks-interval') || '5000';
	$('tasks-auto').checked = Boolean(localStorage.getItem('tasks-auto'));
	$('tasks-auto').onchange = () => {
		localStorage.setItem('tasks-auto', $('tasks-auto').checked ? '1' : '');
		startAutoRefresh();
	};
	$('tasks-interval').onchange = () => {
		localStorage.setItem('tasks-interval', $('tasks-interval').value);
		startAutoRefresh();
	};
	startAutoRefresh();
	setInterval(pollTasks, TASKS_POLL_MS);
}

//Controls ----------------------------------------------------------------------------------------

function currentTarget() {
	return config.targets.find((t) => t.name === $('target').value);
}

function stlinkHost() {
	return ($('stlink-host') && $('stlink-host').value) || 'local';
}

let consolePortsCache = [];

function consoleKind() {
	return ($('uart-console-kind') && $('uart-console-kind').value) || 'stlink';
}

function resolveConsolePort(kind, ports) {
	const list = ports || consolePortsCache || [];
	const hit = list.find((p) => p.kind === kind);
	if (hit) return hit.path;
	//Fallback when list is empty (SSH blip): ACM numbers on the Pi USB bus
	return kind === 'cdc' ? '/dev/ttyACM1' : '/dev/ttyACM0';
}

function updateConsoleHint() {
	const hint = $('uart-console-hint');
	if (!hint) return;
	const kind = consoleKind();
	const path = resolveConsolePort(kind);
	const host = stlinkHost() === 'pi' ? 'Pi' : 'this PC';
	const logOut = ($('opt-LOG_OUT') && $('opt-LOG_OUT').value) || 'uart';
	const match = (kind === 'cdc' && logOut === 'cdc') || (kind === 'stlink' && logOut === 'uart');
	hint.textContent = `Opens ${path} on the ${host}. LOG_OUT=${logOut}` +
		(match ? '' : ` — build/load LOG_OUT=${kind === 'cdc' ? 'cdc' : 'uart'} for shell on this console`);
}

async function refreshConsolePorts() {
	const host = stlinkHost() === 'pi' ? 'pi' : 'local';
	try {
		const r = await api('/api/serial/ports?host=' + encodeURIComponent(host));
		consolePortsCache = r.ports || [];
		showError('');
	} catch (error) {
		consolePortsCache = [];
		showError(error.message || String(error));
	}
	updateConsoleHint();
}

function updateVisibility() {
	const target = currentTarget();
	const isPc = target.board === 'pc';
	const onPi = !isPc && stlinkHost() === 'pi';
	const onLocal = !isPc && stlinkHost() === 'local';
	for (const el of document.querySelectorAll('.show-board')) {
		el.hidden = isPc;
	}
	for (const el of document.querySelectorAll('.show-pc')) {
		el.hidden = !isPc;
	}
	for (const el of document.querySelectorAll('.show-stlink-pi')) {
		el.hidden = !onPi;
	}
	for (const el of document.querySelectorAll('.show-stlink-local')) {
		el.hidden = !onLocal;
	}
	//Folded <details class="fold show-board"> must hide as a unit when target is pc.
	for (const el of document.querySelectorAll('aside details.fold.show-board')) {
		el.hidden = isPc;
	}
	const hint = $('header-hint');
	if (hint) {
		hint.textContent = isPc ? 'pc target' :
			(onPi ? 'ST-LINK on Pi' : 'ST-LINK on this PC');
	}
	const dbg = $('debug-command');
	if (dbg) {
		dbg.textContent = isPc ? '' :
			`./build.sh ${onPi ? 'pi-debug' : 'debug'} ${target.name}`;
	}
	if (!isPc) refreshConsolePorts();
}

function updateForTarget() {
	updateVisibility();
}

function buildControls() {
	const select = $('target');
	for (const t of config.targets) {
		select.add(new Option(t.name, t.name));
	}
	select.value = localStorage.getItem('target') || config.targets[0].name;
	if (!currentTarget()) select.value = config.targets[0].name;
	select.onchange = () => {
		localStorage.setItem('target', select.value);
		updateForTarget();
		refreshLogs();
	};

	const options = $('options');
	for (const [name, option] of Object.entries(config.options)) {
		const label = document.createElement('label');
		label.className = 'field';
		label.textContent = name;
		const input = document.createElement('select');
		input.id = 'opt-' + name;
		for (const value of option.values) {
			const note = value === option.default ? ' (default)' : (option.untested || []).includes(value) ? ' (untested)' : '';
			input.add(new Option(value + note, value));
		}
		input.value = localStorage.getItem('opt-' + name) || option.default;
		if (!option.values.includes(input.value)) input.value = option.default;
		input.onchange = () => localStorage.setItem('opt-' + name, input.value);
		label.appendChild(input);
		options.appendChild(label);
	}
	{
		//Drop stale --port from saved extras; console kind owns the port now.
		let savedArgs = localStorage.getItem('log-args') || '';
		savedArgs = savedArgs.replace(/(^|\s)--port(=\S+|\s+\S+)/g, ' ').replace(/\s+/g, ' ').trim();
		$('log-args').value = savedArgs;
		localStorage.setItem('log-args', savedArgs);
	}
	$('log-args').onchange = () => localStorage.setItem('log-args', $('log-args').value);
	if ($('btn-refresh-console')) {
		$('btn-refresh-console').onclick = () => refreshConsolePorts();
	}
	const kindEl = $('uart-console-kind');
	const logOutEl = $('opt-LOG_OUT');
	if (kindEl) {
		const savedKind = localStorage.getItem('uart-console-kind');
		if (savedKind === 'cdc' || savedKind === 'stlink') {
			kindEl.value = savedKind;
		} else if (logOutEl && logOutEl.value === 'cdc') {
			kindEl.value = 'cdc';
		}
		kindEl.onchange = () => {
			localStorage.setItem('uart-console-kind', kindEl.value);
			updateConsoleHint();
		};
	}
	if (logOutEl) {
		logOutEl.addEventListener('change', () => {
			if (kindEl && (logOutEl.value === 'cdc' || logOutEl.value === 'uart')) {
				kindEl.value = logOutEl.value === 'cdc' ? 'cdc' : 'stlink';
				localStorage.setItem('uart-console-kind', kindEl.value);
			}
			updateConsoleHint();
		});
	}

	const stlink = $('stlink-host');
	if (stlink) {
		stlink.value = localStorage.getItem('stlink-host') || 'local';
		if (!(config.stlink_hosts || []).includes(stlink.value)) stlink.value = 'local';
		stlink.onchange = () => {
			localStorage.setItem('stlink-host', stlink.value);
			updateVisibility();
		};
	}
	if ($('pi-ops-link') && config.pi_ops_url) $('pi-ops-link').href = config.pi_ops_url;

	const suites = $('test-suite');
	for (const suite of config.test_suites) suites.add(new Option(suite, suite));
	suites.value = localStorage.getItem('test-suite') || 'all';
	if (!config.test_suites.includes(suites.value)) suites.value = 'all';
	suites.onchange = () => localStorage.setItem('test-suite', suites.value);

	for (const button of document.querySelectorAll('aside button[data-action]')) {
		button.onclick = () => start(button.dataset.action, button.dataset.scope);
	}
	updateForTarget();
}

//extra: more request fields, e.g. the text or log file for decode
async function start(action, scope, extra = {}) {
	showError('');
	const meta = config.actions[action];
	if (!meta) {
		showError('unknown action "' + action + '" — restart ./build.sh gui to load the new server');
		return;
	}
	const request = {action, ...extra};
	const target = currentTarget().name;
	if (action === 'build') {
		request.options = Object.fromEntries(Object.keys(config.options).map((n) => [n, $('opt-' + n).value]));
		if (scope === 'target') request.target = target;
	} else if (meta.target) {
		request.target = target;
	}
	if (['uart', 'semi', 'swo'].includes(action)) {
		let args = $('log-args').value.trim();
		if (pcTimeOn() && !/(^|\s)--host-time(\s|$)/.test(args)) {
			args = (args ? args + ' ' : '') + '--host-time';
		}
		if (action === 'uart') {
			//Console kind always wins; strip any stale --port left in extra args (e.g. old ACM0).
			args = args.replace(/(^|\s)--port(=\S+|\s+\S+)/g, ' ').replace(/\s+/g, ' ').trim();
			const port = resolveConsolePort(consoleKind());
			if (port) {
				args = `--port ${port}` + (args ? ' ' + args : '');
			}
		}
		request.args = args;
	}
	if (action === 'uart') request.baud = $('opt-BAUD').value;	//the build option, so both ends match
	if (action === 'test') request.suite = $('test-suite').value;
	if (action === 'coverage') {
		request.kind = extra.kind;
		if (extra.kind === 'dump') request.target = target;
	}
	//Board flash/console: follow ST-LINK host (local PC vs Pi).
	if (['openocd', 'kill-openocd', 'load', 'uart', 'semi', 'swo', 'pi-ops-gui'].includes(action) ||
		(action === 'coverage' && extra.kind === 'dump')) {
		request.stlink_host = ($('stlink-host') && $('stlink-host').value) || 'local';
	}
	try {
		const summary = await api('/api/jobs', request);
		addJob(summary);
		select(summary.id);
		if (action === 'coverage') watchCoverageJob(summary.id);
	} catch (error) {
		showError(error.message);
	}
}

//Saved logs (build/logs) for "decode from log", newest first
async function refreshLogs() {
	const list = $('log-file');
	const previous = list.value;
	let logs = [];
	try {
		logs = await api('/api/logs');
	} catch (error) {
		showError(error.message);
	}
	list.innerHTML = '';
	for (const log of logs) {
		const when = new Date(log.mtime * 1000).toLocaleString();
		list.add(new Option(`${log.name}  (${Math.ceil(log.size / 1024)} KB, ${when})`, log.name));
	}
	if (!logs.length) list.add(new Option('no logs yet (UART, Semihosting and SWO save them)', ''));
	if (logs.some((l) => l.name === previous)) list.value = previous;
	const decodeLog = $('decode-log');
	if (decodeLog) decodeLog.disabled = !logs.length || currentTarget().board === 'pc';
}

function watchCoverageJob(id) {
	const job = jobs.get(id);
	if (job) job.refreshCoverage = true;
}

async function refreshCoverage() {
	const statusEl = $('coverage-status');
	const summaryEl = $('coverage-summary');
	let status;
	try {
		status = await api('/api/coverage');
	} catch (error) {
		statusEl.textContent = 'cannot read coverage status: ' + error.message;
		return;
	}
	const when = (kind) => {
		const info = status[kind];
		if (!info.ready) return kind + ': no report yet';
		//Prefer host-formatted local time (PC timezone + %Z); fall back to browser locale
		const at = info.mtime_local || (info.mtime
			? new Date(info.mtime * 1000).toLocaleString(undefined, {
				year: 'numeric', month: '2-digit', day: '2-digit',
				hour: '2-digit', minute: '2-digit', second: '2-digit',
				timeZoneName: 'short'})
			: '');
		return kind + ': ready' + (at ? ' (' + at + ')' : '');
	};
	statusEl.textContent = when('pc') + ' · ' + when('board') +
		(status.gcda_count ? ` · ${status.gcda_count} board .gcda` : '');
	$('coverage-view-pc').disabled = !status.pc.ready;
	$('coverage-view-board').disabled = !status.board.ready;
	const text = [status.pc.summary, status.board.summary].filter(Boolean).join('\n---\n');
	summaryEl.textContent = text;
	summaryEl.hidden = !text;
}

function wireCoverage() {
	$('coverage-pc').onclick = () => start('coverage', null, {kind: 'pc'});
	$('coverage-dump').onclick = () => start('coverage', null, {kind: 'dump'});
	$('coverage-board').onclick = () => start('coverage', null, {kind: 'board'});
	$('coverage-view-pc').onclick = () => window.open('/coverage/pc/index.html', '_blank');
	$('coverage-view-board').onclick = () => window.open('/coverage/board/index.html', '_blank');
	$('coverage-refresh').onclick = refreshCoverage;
	refreshCoverage();
}

function wireDecode() {
	$('decode-tab').onclick = () => {
		const job = jobs.get(selected);
		if (!job) {
			showError('no tab selected: open the UART, Semihosting or SWO tab that shows the fault');
			return;
		}
		start('decode', null, {text: job.lines.map((l) => l.text).join('\n'), source: 'from ' + job.summary.title});
	};
	$('decode-log').onclick = () => {
		if ($('log-file').value) start('decode', null, {log: $('log-file').value});
	};
	$('decode-text').onclick = () => start('decode', null, {text: $('fault-text').value, source: 'pasted'});
	$('refresh-logs').onclick = refreshLogs;
}

//Close a finished tab, here and on the server
async function removeJob(id) {
	await api(`/api/jobs/${id}/remove`, {});
	const job = jobs.get(id);
	if (job && job.source) job.source.close();
	jobs.delete(id);
}

//Close a finished tab and select another one if it was the selected one
async function closeTab(id) {
	try {
		await removeJob(id);
	} catch (error) {
		showError(error.message);
		return;
	}
	if (selected === id) selectLast();
	else renderTabs();
}

//The tab's x: a running command is stopped first (like Stop) and the tab closes when it has ended.
//That needs a second click within CONFIRM_MS, as with confirmed(); the state is kept on the job
//because renderTabs() makes new buttons.
function closeOrStop(job) {
	const s = job.summary;
	if (s.state !== 'running') {
		closeTab(s.id);
		return;
	}
	if (!job.closeArmed) {
		job.closeArmed = setTimeout(() => {
			job.closeArmed = null;
			renderTabs();
		}, CONFIRM_MS);
		renderTabs();
		return;
	}
	clearTimeout(job.closeArmed);
	job.closeArmed = null;
	job.closeWhenDone = true;
	api(`/api/jobs/${s.id}/stop`, {}).catch((e) => showError(e.message));
}

//Same request again in the same tab; the server checks it again (a saved log may be gone).
//A UART tab takes the BAUD selected now, for an image rebuilt at another rate.
async function rerun(id) {
	const job = jobs.get(id);
	if (!job || job.summary.state === 'running') return;
	showError('');
	try {
		job.summary = await api(`/api/jobs/${id}/rerun`, {baud: $('opt-BAUD').value});
	} catch (error) {
		showError(error.message);
		return;
	}
	job.lines = [];
	openStream(job);
	renderTabs();
	if (id === selected) renderOutput();
}

function selectLast() {
	const remaining = [...jobs.keys()];
	select(remaining.length ? remaining[remaining.length - 1] : null);
}

//The input box's text plus the chosen line ending, exactly; the server writes it to the command's
//stdin (uart.py sends it to the board) and shows it as a "» sent" line
async function sendInput() {
	const text = $('send-text').value + $('line-ending').value;
	if (!text || selected === null) return;
	showError('');
	try {
		await api(`/api/jobs/${selected}/input`, {text});
		$('send-text').value = '';
	} catch (error) {
		showError(error.message);
	}
}

//A shell command button: the command plus the chosen line ending, like typing it and pressing
//Enter. The shell only runs a line once \r or \n ends it, so "none" sends \n here.
async function sendCommand(command) {
	if (selected === null) return;
	showError('');
	try {
		await api(`/api/jobs/${selected}/input`, {text: command + ($('line-ending').value || '\n')});
	} catch (error) {
		showError(error.message);
	}
}

//Buttons that stop or restart the board need a second click within CONFIRM_MS: the first one only
//changes the label. Done in the page because confirm() dialogs are blocked in some embedded browsers.
const CONFIRM_MS = 3000;
function confirmed(button) {
	if (button.dataset.armed) {
		clearTimeout(Number(button.dataset.armed));
		delete button.dataset.armed;
		button.textContent = button.dataset.label;
		button.classList.remove('armed');
		return true;
	}
	button.dataset.label = button.textContent;
	button.textContent = `${button.dataset.label}: click again`;
	button.classList.add('armed');
	button.dataset.armed = String(setTimeout(() => {
		delete button.dataset.armed;
		button.textContent = button.dataset.label;
		button.classList.remove('armed');
	}, CONFIRM_MS));
	return false;
}

function wireCommandBar() {
	for (const button of document.querySelectorAll('[data-command]')) {
		button.onclick = () => {
			if ('confirm' in button.dataset && !confirmed(button)) return;
			sendCommand(button.dataset.command);
		};
	}
	for (const button of document.querySelectorAll('[data-led]')) {
		button.onclick = () => sendCommand(`led ${$('led-colour').value} ${button.dataset.led}`);
	}
	$('fault').onclick = () => {
		if (confirmed($('fault'))) sendCommand(`fault ${$('fault-kind').value}`);
	};
}

function wireToolbar() {
	wireCommandBar();
	$('send').onclick = sendInput;
	$('send-text').onkeydown = (event) => {
		if (event.key === 'Enter') sendInput();
	};
	$('line-ending').value = localStorage.getItem('line-ending') ?? '\n';
	$('line-ending').onchange = () => localStorage.setItem('line-ending', $('line-ending').value);
	$('pc-time').checked = Boolean(localStorage.getItem('pc-time'));
	$('pc-time').onchange = () => {
		localStorage.setItem('pc-time', $('pc-time').checked ? '1' : '');
		renderOutput();
	};
	$('filter').oninput = renderOutput;
	for (const box of document.querySelectorAll('[data-level]')) box.onchange = renderOutput;
	$('follow').onchange = renderOutput;
	$('stop').onclick = () => api(`/api/jobs/${selected}/stop`, {}).catch((e) => showError(e.message));
	$('close').onclick = () => closeTab(selected);
	$('rerun').onclick = () => rerun(selected);
	//Clear: the server drops the lines too, so a page reload doesn't bring them back
	$('clear').onclick = async () => {
		const job = jobs.get(selected);
		if (!job) return;
		try {
			await api(`/api/jobs/${selected}/clear`, {});
		} catch (error) {
			showError(error.message);
			return;
		}
		job.lines = [];
		renderOutput();
	};
	$('clear-finished').onclick = async () => {
		showError('');
		for (const job of [...jobs.values()]) {
			if (job.summary.state === 'running') continue;
			try {
				await removeJob(job.summary.id);
			} catch (error) {
				showError(error.message);
			}
		}
		if (!jobs.has(selected)) selectLast();
		else renderTabs();
	};
	$('save').onclick = () => {
		const job = jobs.get(selected);
		if (!job) return;
		const blob = new Blob([job.lines.map(lineSaveText).join('\n') + '\n'], {type: 'text/plain'});
		const link = document.createElement('a');
		link.href = URL.createObjectURL(blob);
		link.download = `${job.summary.title.replace(/\s+/g, '_')}_${job.summary.id}.log`;
		link.click();
		URL.revokeObjectURL(link.href);
	};
	//Scrolling up stops following; scrolling back to the bottom starts it again
	$('output').addEventListener('scroll', () => {
		const out = $('output');
		$('follow').checked = out.scrollHeight - out.scrollTop - out.clientHeight < 30;
	});
}

function wireAsideResize() {
	const aside = $('aside');
	const handle = $('aside-resize');
	if (!aside || !handle) return;
	const min = 220, max = 640;
	const apply = (px) => {
		const width = Math.min(max, Math.max(min, px));
		document.documentElement.style.setProperty('--aside-width', width + 'px');
		localStorage.setItem('aside-width', String(width));
	};
	const saved = Number(localStorage.getItem('aside-width'));
	if (saved) apply(saved);
	handle.addEventListener('pointerdown', (event) => {
		event.preventDefault();
		handle.classList.add('dragging');
		handle.setPointerCapture(event.pointerId);
		const onMove = (e) => apply(e.clientX);
		const onUp = () => {
			handle.classList.remove('dragging');
			handle.releasePointerCapture(event.pointerId);
			handle.removeEventListener('pointermove', onMove);
			handle.removeEventListener('pointerup', onUp);
		};
		handle.addEventListener('pointermove', onMove);
		handle.addEventListener('pointerup', onUp);
	});
}

async function init() {
	try {
		config = await api('/api/config');
	} catch (error) {
		showError('cannot reach the gui server: ' + error.message);
		return;
	}
	buildControls();
	wireToolbar();
	wireAsideResize();
	wireTaskPanel();
	wireDecode();
	wireCoverage();
	refreshLogs();
	//Jobs started before a page reload keep running on the server; show them again
	const existing = await api('/api/jobs');
	for (const summary of existing) addJob(summary);
	select(existing.length ? existing[existing.length - 1].id : null);
}

init();
