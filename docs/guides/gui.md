# Web GUI

```sh
./build.sh gui                    # opens http://127.0.0.1:8765 in the browser
./build.sh gui --port 9000 --no-browser
```
A web page for everything `build.sh` does. The server is `scripts/gui/server.py` (Python standard library only, nothing to install, nothing loaded from the internet); the page is `scripts/gui/static/`. It listens on 127.0.0.1, so only this machine can reach it. Ctrl-C stops the server and every command it started.

Each button runs a `./build.sh` command, and the command is shown above its output, so anything the page does can be repeated in a terminal.

## Controls
- **Target** and the build options (`CLOCK`, `LOG`, `OPT`, `DEMO`, `COLOUR`). Targets and option values are read from `SConstruct`, so they can't drift from the build. The choices are remembered in the browser.
- **Build**: Build target, Build all, Clean.
- **Board**: OpenOCD, Load, Load semi. Load stops OpenOCD when it is done; Load semi leaves it running.
- **Logs**: UART, Semihosting (with extra arguments such as `--port` or `--decode`), Run on PC.
- **Decode a fault**: from the selected tab (a live UART or Semihosting session), from a saved log in `build/logs/`, or from pasted lines.
- **Other**: Logic analyzer. Debugging (`gdb -tui`) is interactive and still needs a terminal; the page shows the command.

Board-only buttons are disabled when `pc` is selected, and Run on PC when a board target is.

## Output tabs
Every command gets a tab showing whether it is running, finished or failed. In a tab:
- log colours as in a terminal; the commands run in a pseudo-terminal, so tools keep colours and print line by line
- E/W/I/D level filter and a text filter
- follow: scrolling up stops following, scrolling to the bottom starts it again
- **Stop** sends Ctrl-C (then SIGTERM, SIGKILL), so `semi` and `uart` clean up as they would in a terminal
- **Clear** empties the tab; the command keeps running
- **Save** downloads the output as plain text
- **Close** removes a finished tab

**Clear finished** (top right) closes every tab whose command has ended. Commands keep running when the page is reloaded or closed, and their tabs come back with the output so far (the last 20000 lines per command).

## API
The page uses a small JSON API, described at the top of `scripts/gui/server.py`. `test/test_gui_server.py` tests it without a board or browser and runs in CI.
