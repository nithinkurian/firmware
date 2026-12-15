#!/usr/bin/env bash
#One-shot LAN smoke against the Nucleo: ping + HTTP GET /. Appends a timestamped
#OK/FAIL line to a log. Meant to run on the Pi (timer or manual).
#Env: NUCLEO_IP (default 192.168.1.61), BENCH_WATCH_LOG (default ~/bench_watch.log)
set -u

NUCLEO_IP="${NUCLEO_IP:-192.168.1.61}"
LOG="${BENCH_WATCH_LOG:-$HOME/bench_watch.log}"
ts=$(date -Is)
ping_ok=0
http_ok=0
detail=

if ping -c 3 -W 2 "$NUCLEO_IP" >/dev/null 2>&1; then
	ping_ok=1
else
	detail="${detail}ping_fail "
fi

body=$(curl -fsS --connect-timeout 3 --max-time 5 "http://${NUCLEO_IP}/" 2>/dev/null) || true
if [ -n "${body:-}" ]; then
	http_ok=1
else
	detail="${detail}http_fail "
fi

if [ "$ping_ok" -eq 1 ] && [ "$http_ok" -eq 1 ]; then
	status=OK
	rc=0
else
	status=FAIL
	rc=1
fi

printf '%s %s ping=%s http=%s %sip=%s\n' \
	"$ts" "$status" "$ping_ok" "$http_ok" "${detail:-}" "$NUCLEO_IP" >>"$LOG"
exit "$rc"
