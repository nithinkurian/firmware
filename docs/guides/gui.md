# Web GUI

```sh
./build.sh gui                    # opens http://127.0.0.1:8765 in the browser
./build.sh gui --port 9000 --no-browser
```
A web page for everything `build.sh` does. The server is `scripts/gui/server.py` (Python standard library only, nothing to install, nothing loaded from the internet); the page is `scripts/gui/static/`. It listens on 127.0.0.1, so only this machine can reach it. Ctrl-C stops the server and every command it started.

Each button runs a `./build.sh` command, and the command is shown above its output, so anything the page does can be repeated in a terminal.

## Controls
- **Target** and the build options (`CLOCK`, `LOG`, `LOG_OUT`, `BAUD`, `OPT`, `DEMO`, `COLOUR`, `UART_DMA`, `COVERAGE`). Targets, option values and their defaults are read from `SConstruct`, so they can't drift from the build; to change the default baud rate, edit `baud_default` (and `baud_rates` for the list) there. The rates above the ST-LINK's known 2 Mbit/s (`baud_untested`) are marked "untested"; they build with a warning. The choices are remembered in the browser. Drag the vertical bar between the left sidebar and the output to resize; the width is remembered.
- **Build**: Build target, Build all, Clean.
- **Board**: OpenOCD, **Kill OpenOCD** (`./build.sh kill-openocd`), Load. Load stops OpenOCD when it is done for a `LOG_OUT=uart` image and leaves it running for `semi` and `swo`, which need it. With `COVERAGE=1`, Load leaves OpenOCD up so `./build.sh coverage dump` can attach. Kill OpenOCD clears a stuck or leftover server before starting again.
- **Nucleo LAN**: **Ping .61** (`ping 192.168.1.61`), **HTTP GET /** (`curl http://192.168.1.61/`), **Open in browser**. Host-side smoke for the board’s ARP/ICMP/HTTP stack; needs the ETH image loaded and RJ45 linked.
- **Logs**: UART, Semihosting, SWO (with extra arguments such as `--port` or `--decode`), Run on PC. Semihosting and SWO start their own OpenOCD and need an image built with the matching `LOG_OUT`. UART listens at the page's `BAUD`, the same value the build uses, unless the extra arguments give `--baud`; Rerun on a UART tab takes the `BAUD` selected at that moment, so after rebuilding and loading at another rate, Rerun listens at the new one.
- **Decode a fault**: from the selected tab (a live UART, Semihosting or SWO session), from a saved log in `build/logs/`, or from pasted lines.
- **Tests**: Run tests with a suite (`all`, or one of `lint`, `uart`, `swo`, `consoles`, `kernel`, `driver`, `shell`, `smoke`, `gui`, `coverage`); runs `./build.sh test [suite]`. See "Tests" below. `coverage` needs `gcovr` and is slower (not in `all`).
- **Coverage**: **Run PC** (`./build.sh coverage pc`), **Dump board** (`./build.sh coverage dump <target>` — in-RAM bundle + GDB memory dump), **Board report** (`./build.sh coverage board`); **View PC** / **View board** open the HTML under `build/coverage/`. Board flow: `COVERAGE=1` load, exercise, Dump board, Board report. Details: [Coverage](coverage.md).
- **Other**: Logic analyzer. Debugging (`gdb -tui`) is interactive and still needs a terminal; the page shows the command.

Board-only buttons are disabled when `pc` is selected, and Run on PC when a board target is.

## Output tabs
Every command gets a tab named after it, with a dot showing whether it is running, finished or failed, and a **×** that closes it. On a running tab the × needs a second click within 3 s (the first one turns it into "stop? ×"), then stops the command and closes the tab when it has ended. In a tab:
- log colours as in a terminal; the commands run in a pseudo-terminal, so tools keep colours and print line by line
- E/W/I/D level filter and a text filter
- follow: scrolling up stops following, scrolling to the bottom starts it again
- **Rerun** runs the same command again in the same tab, once it has ended (for a decode of pasted text or a tab, with the same input)
- **Stop** sends Ctrl-C (then SIGTERM, SIGKILL), so `uart`, `semi` and `swo` clean up as they would in a terminal
- **Clear** empties the tab; the command keeps running
- **Save** downloads the output as plain text
- **Close** removes a finished tab, like its ×
- **Input** (running UART and Run on PC tabs): a text box, a line ending (LF `\n`, CR `\r`, CR LF `\r\n` or none) and Send (or Enter). Exactly the text plus the chosen ending goes to the command's stdin, nothing else; `uart.py` sends it to the board, and the PC firmware reads it itself. The tab shows what went out as `» sent "help\n"`, and the console shell answers with `I shell : > help` and its output (commands: see [Console](console.md#shell-commands)). The line ending choice is remembered in the browser.
- **PC time** (toolbar checkbox): prefixes each line with the host clock (`[HH:MM:SS.mmm]`, same idea as `uart.py --host-time`). For UART / Semihosting / SWO it also adds `--host-time` so `build/logs/` matches. Useful to time a slow **Dump board** job. Remembered in the browser.
- **Shell buttons** (under the input box): one click sends a console shell command with the chosen line ending (`\n` when it is "none", since the shell needs a line end): `help`, `tasks`, `status`, `eth` (link / IP `192.168.1.61` / MAC / RX·TX / HTTP hits; also `http://192.168.1.61/`), `errors`, `errors clear`, an LED (pick the colour, then on or off), `leds sweep` (bench 16-LED bank), `fault` (pick div0, undef or invstate) and `reset`. Board gcov dump is **Coverage → Dump board**, not a shell button. `fault` and `reset` need a second click within 3 s (the first one changes the label to "click again"); a page button rather than a browser dialog, which embedded browsers may block. The list is in `scripts/gui/static/index.html`; keep it in step with `src/app/shell.c`.
- **Tasks panel** (UART and Run on PC tabs, above the output): the last `tasks` answer as a table, with a state badge and bars for CPU and stack use (stack bar amber from 50 %, red from 75 %). The server reads the table from the output (`GET /api/jobs/<id>/tasks`), so typing `tasks` or pressing the shell button fills it as well. The 5 s status report's `stack` line refreshes the stack bars. A boot banner empties the panel, and so does Clear. **Refresh** sends `tasks` once. **refresh every** 2, 5 or 10 s sends it on a timer while the command runs, and each answer also shows in the output. CPU is measured from one `tasks` to the next, and the line next to the toggle says over how long. The panel can be folded; that and the auto refresh setting are remembered in the browser.

**Clear finished** (top right) closes every tab whose command has ended. Commands keep running when the page is reloaded or closed, and their tabs come back with the output so far (the last 20000 lines per command).

## Tests
`./build.sh test [suite...]` (`test/run_tests.sh`) runs the tests that need no board, the same checks as CI; with no suite it runs all of them. Each suite prints `=== PASS <name>` or `=== FAIL <name>`, a failing one doesn't stop the others, and the last line counts them; the exit code is 0 only when all passed, so the tab's dot shows the result.

| Suite | What it checks |
|---|---|
| `lint` | `bash -n` and shellcheck of `build.sh`, `run.sh` and the test scripts |
| `uart` | `scripts/uart.py` on a pseudo-terminal |
| `swo` | the SWO decoder, `scripts/swo.py` |
| `consoles` | `./build.sh semi` and `swo` with a fake OpenOCD |
| `kernel` | kernel timeouts and the timeout list (tick wrap-around) |
| `driver` | the driver lifecycle (`services/driver.c`) |
| `smoke` | builds the pc target, runs it and checks its output |
| `gui` | this server's API; builds and runs the pc target through a second server on a free port |

The page reads the suite list from `test/run_tests.sh --list`, so adding a suite there adds it to the page.

## API
The page uses a small JSON API, described at the top of `scripts/gui/server.py`. `test/test_gui_server.py` tests it without a board or browser and runs in CI.
