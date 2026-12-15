# Console: logs, LEDs and tools

## Log lines
Every line comes from `LOG_ERR/WRN/INF/DBG` in `src/services/include/log.h` and has the same layout: time since start (HH:MM:SS.mmm), level letter, tag, message. The first lines are a boot banner: board, RTOS, build ID (for `decode`), git revision (`-dirty` if built with uncommitted changes), build time, why the chip reset (power-on, NRST pin, software/debugger, watchdog, brown-out; from `RCC_RSR`), the system clock, and the log output (`LOG_OUT`). Every 5 s two status lines follow: the message counters, and the stack use of each task.
```text
00:00:00.000 I boot   : h7 CustomRTOS build=09174b55 git=fb61fd8 (Dec 11 2026 00:15:02)
00:00:00.000 I boot   : reset cause: NRST pin (reset button or ST-LINK), clock: PLL1 400 MHz (HSI)
00:00:00.000 I boot   : log output: UART (ST-LINK VCP) at 115200 baud, tx and rx by DMA
00:00:00.001 I boot   : starting the scheduler, a message every 5000 ms
00:00:05.009 I status : messages sent=1 received=0
00:00:05.009 I stack  : blink 912/2048 (44%), notify 840/2048 (41%), rx 1004/2048 (49%), timer 1144/2048 (55%)
00:00:05.014 I rx     : got "Welcome to RTOS" (16 bytes)
```
The log-output line is separate so a long reset-cause string and `, tx and rx by DMA` both fit (`LOG_LINE_MAX` is 192 with colours). `UART_DMA=0` omits the DMA part.
`rx 1004/2048 (49%)` means the rx task has needed at most 1004 bytes of its 2048-byte stack so far. Every stack is filled with a known pattern when the task is created, and the report counts how much of the pattern has been overwritten. A task above 75% gets a warning line naming it, and its stack should be made bigger. The PC build prints `stack : not measured on pthread` (host threads have no painted stack). The numbers above are an illustration; read the real ones from the board.

Levels: info says what happened, a few lines every 5 s. Debug adds the detail behind it: tasks starting, the timer sending, every notification and blink, button presses (`gpio : BUTTON edge`), and LED changes on the PC (`gpio : YELLOW on`). Debug lines are shown by default; `./build.sh LOG=inf` hides them.

Colours: the time is dark gray. The level letter is bold red `E`, bold yellow `W`, bold green `I` or gray `D`. Each tag keeps its own colour, so one task's lines are easy to follow. Error messages are bold red, warnings yellow, info in the normal colour, and debug messages gray so they stay in the background. The boot lines are white on yellow, so a restart stands out when scrolling back. `COLOUR=0` turns colours off.

Where the bytes go (USART3, user-USB CDC, semihosting or SWO, chosen with `LOG_OUT`, and why lines never mix) is in [Debug](debug.md#where-output-goes).

## LEDs
| LED | Meaning |
|---|---|
| All three | On briefly at reset (lamp test) |
| Yellow | Heartbeat: short flash every second, two long blinks after each received message |
| Blue | Short pulse for every message received from the queue |
| Red | Errors only: turned on by any `LOG_ERR` and stays on; blinks the fault code in fault handlers |

The pins are in [the board page](../../src/bsp/h7/board.md).

## UART tool
`./build.sh uart` (`scripts/uart.py`, plain Python, no pyserial) finds the ST-LINK port, shows the output with colours and writes a clean copy with PC timestamps to `build/logs/`. Add `--host-time` (or GUI **PC time**) to prefix the live screen with `[HH:MM:SS.mmm]` as well. Close gtkterm first: two programs on one port each get part of the bytes.
```sh
./build.sh uart                                              # monitor, Ctrl-C to stop
./build.sh uart --expect 'boot .*build=' --expect 'rx +: got' # PASS once both appear in order, else exit 1 after 30 s
./build.sh uart --decode h7-rtos                             # decode fault dumps as they arrive
./build.sh uart --decode h7-rtos --allow-errors --expect 'UsageFault'   # check a DEMO=fault_* build
```
With `--expect`, any `E` line fails the run (exit 2) unless `--allow-errors` is given. `--fail REGEX` adds more failure patterns. `--port -` reads stdin. `--baud` takes the Linux termios speeds from 9600 to 4000000 and must match the rate the image was built with (`./build.sh BAUD=921600 h7-rtos`; default 115200, set in `SConstruct` as `baud_default`). Without `--baud` the tool uses the `BAUD=` in `build/scons/<target>/build_info.txt` of the `--decode` target, else 115200. The ST-LINK/V2-1 bridge on the MB1137 is known to carry up to 2 Mbit/s; `BAUD=3000000` and `4000000` still build, with a warning (and the GUI marks them "untested"), so they can be tried, and `uart.py` warns too when it opens the ST-LINK above 2 Mbit/s. The boot banner shows the rate the firmware set: `log output: uart at 115200 baud`. `test/test_uart_tool.py` tests the tool on a pseudo-terminal and runs in CI.

Typing: lines typed in the terminal running `./build.sh uart` go to the board after Enter, exactly as typed (ending in `\n`, nothing added), and the console task runs each one as a shell command (below). `--send TEXT` sends bytes once the port is open, with `\n`, `\r`, `\t` and `\xNN` escapes, for scripted checks: `./build.sh uart --send 'tasks\n' --expect 'shell +: console +2 +running'`. The GUI's UART and Run on PC tabs have an input box with a line ending choice (see [Web GUI](gui.md)); `uart.py` forwards whatever comes on its stdin, so a pipe works too. On the PC build, the console task reads stdin: type into `./build.sh run pc`.

### Shell commands
With `LOG_OUT=uart` or `LOG_OUT=cdc` (and on the PC), each typed line is a command: words separated by spaces, `\r` or `\n` ends the line. Every answer is a log line tagged `shell`, starting with the command echoed back (`I shell : > led red on`). An unknown command or wrong arguments give a `W` line with the usage. The code is in `src/app/shell.c`; the commands run in the console task.

| Command | What it does |
|---|---|
| `help` | the commands with their usage |
| `tasks` | one line per task, idle and timer included: priority, state (`running` is the console task itself; `ready`, `blocked`; FreeRTOS also `suspended`, which includes waiting with no time limit; `-` on the PC, where the host schedules the threads), cpu and stack used/size (`-` when not measured: PC, FreeRTOS idle task). cpu is the share of the time since the previous `tasks` (since the start the first time; the last line says which), from cycle counts on the board (DWT `CYCCNT`, counted at each context switch on h7-rtos, FreeRTOS run time stats on h7-free); idle's share is the free CPU time. `<0.1%` is a task that ran but for less than 0.05 %, `0.0%` one that didn't run at all. On the PC it is each thread's host CPU time over wall time, close to 0 % |
| `led <yellow\|blue\|red> <on\|off>` | switches an LED; the blink and rx tasks keep driving yellow and blue, so those change back soon |
| `leds [mask\|sweep]` | bench 16-LED morpho bank ([Bench station](bench_station.md)): no args prints mask; `0xA5A5` sets bits; `sweep` lights each LED in turn |
| `fault <undef\|invstate\|div0>` | a UsageFault in the console task, the same faults as the `DEMO=fault_*` builds but without a rebuild; the fault dump comes out and the board stops (use `--decode`). On the PC: a warning |
| `errors [clear]` | receive error counters of the console UART: overrun, framing, noise, parity, dropped (no room in the receive ring); `clear` zeroes them |
| `status` | the message counters and stack report now, instead of at the next 5 s report |
| `eth` | Ethernet status: link, IP, MAC, RX/TX, HTTP hits; serves `GET /` and answers `ping` — [Bench LAN](bench_lan.md) |
| `coverage` | PC + `COVERAGE=1` only: write `.gcda` on the host. Board dumps are host-only (`./build.sh coverage dump` / GUI **Dump board** — see [Coverage](coverage.md)); there is no UART `coverage` command on STM32 |
| `reset` | starts over: on the board a system reset (`SYSRESETREQ`), and the banner says `reset cause: software reset`; on the PC the program executes itself again on the same stdin and stdout, so the GUI tab or pipe carries on, and the banner says `software reset (cpu_reset re-executed the program)` |

Example of a second `tasks` on h7-rtos (numbers vary):
```
I shell  : > tasks
I shell  : task       pri  state        cpu  stack used/size
I shell  : idle         0  ready      ...%  ...
I shell  : timer        7  blocked    ...%  ...
I shell  : blink        2  blocked    ...%  ...
I shell  : notify       2  blocked    ...%  ...
I shell  : rx           2  blocked    ...%  ...
I shell  : console      2  running    ...%  ...
I shell  : cpu over the last 5000 ms
```

## USB CDC console
For an image built with `LOG_OUT=cdc`. Log and shell use the Nucleo **user USB** connector (CN13 → STM32 OTG FS), not the ST-LINK VCP. On the Pi (ST-LINK + user USB both plugged in):
```sh
./build.sh COVERAGE=0 LOG_OUT=cdc h7-rtos
./build.sh pi-load h7-rtos
ssh pi@192.168.1.60 'lsusb; ls -l /dev/ttyACM*'
# expect 0483:374b (ST-LINK → ttyACM0) and cafe:4001 (CDC → ttyACM1)
./build.sh pi-uart --port /dev/ttyACM1 --send 'help\n' --expect 'shell +: > help'
```
BAUD is ignored (USB packet framing). Flash still goes through ST-LINK/OpenOCD.

**Pi / PC GUI:** pick **console** from the labeled list (ST-LINK VCP vs MCU CDC) — no path typing. Boot banner says `log output: CDC (user USB)` or `UART (ST-LINK VCP)`. Redeploy Pi page: `./build.sh pi-ops-gui`.

Dual-shell mux (both ports at once) is out of scope.

## Semihosting console
For an image built with `LOG_OUT=semi`. `./build.sh semi <target>` is the same console as `uart`, but semihosting output appears wherever OpenOCD prints, so `semi` starts OpenOCD itself and sends its output into the tool with `--port -`. Once OpenOCD listens, it flashes `firmware.elf`. The options are the same as for `uart`, and logs go to `build/logs/semi_*.log`. OpenOCD's own `Info :` lines appear too. Stop any other OpenOCD first, because the ST-LINK can only be used by one. Ctrl-C stops both.
```sh
./build.sh LOG_OUT=semi h7-rtos
./build.sh semi h7-rtos
./build.sh semi h7-rtos --decode h7-rtos --expect 'rx +: got'
```

## SWO console
For an image built with `LOG_OUT=swo`. `./build.sh swo <target>` starts OpenOCD with SWO capture into a FIFO, flashes `firmware.elf` once OpenOCD listens, and passes the capture through `scripts/swo.py`, which strips the ITM packet framing and keeps stimulus port 0. The text then goes into the UART tool as with `semi`, with logs in `build/logs/swo_*.log`. OpenOCD's own output goes to a temporary log and is shown only if OpenOCD stops. `swo.py` warns on stderr when the ITM reports an overflow (bytes were lost).
```sh
./build.sh LOG_OUT=swo h7-rtos
./build.sh swo h7-rtos --expect 'rx +: got'
SWO_FREQ=1000000 ./build.sh swo h7-rtos     # if HAL_SWO_DEFAULT_BAUD was changed to match
```
The OpenOCD command, the trace clock and newer OpenOCD versions are covered in [Debug](debug.md#swo-setup). `test/test_consoles.py` runs both consoles against fake `openocd` and `gdb` programs in CI.

## Decoding a fault
A fault handler logs CFSR/HFSR, the stacked registers, a `build=` line and a `trace` of return addresses, then blinks the red LED (1 = HardFault, 2 = MemManage, 3 = BusFault, 4 = UsageFault). `./build.sh decode <target> [log]` turns that into function, file:line and source line for PC, LR and the call chain. It warns when `firmware.elf` doesn't have the dump's build ID (the board runs another build, for example one with other options that wasn't reflashed).
```sh
./build.sh decode h7-rtos                          # paste the lines, then Ctrl-D
./build.sh decode h7-rtos build/logs/uart_*.log    # from a saved log
./build.sh uart --decode h7-rtos                   # live, as dumps arrive
```
The GUI decodes from the selected tab, a saved log or pasted lines ([GUI](gui.md)). The dump format is described in [Startup](../../src/bsp/h7/startup/startup.md#faults).
