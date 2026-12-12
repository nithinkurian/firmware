# Demos

`./build.sh DEMO=<name>` compiles one experiment from `src/app/demo.c`. `main()` calls `demo_start()` after the boot banner: fault demos fire there, the task demos create their own tasks next to the normal application. The setting is not remembered: the next build without `DEMO` goes back to the normal firmware.

| DEMO | What it does |
|---|---|
| `none` (default) | Normal firmware |
| `fault_undef` | Executes `0xFFFFFFFF` written to DTCM at `0x20010000`, UsageFault (undefined instruction) |
| `fault_invstate` | Jumps to an even address (Thumb bit clear), UsageFault (invalid state) |
| `fault_div0` | Integer divide by zero with the DIV_0_TRP trap enabled, UsageFault |
| `fault_div0_task` | Same, inside a demo task, so the fault frame is on PSP |
| `fpu_tasks` | Two demo tasks hold values in S16 across context switches, log every 1000 checks, error on a mismatch |
| `mco2` | Outputs SYSCLK/8 on MCO2 (PC9, CN8 pin 4) for a scope or logic analyzer: 8 MHz, or 50 MHz with `CLOCK=pll400` |
| `watchdog` | After 10 s the blink task stops feeding IWDG1; the board resets and the banner shows `independent watchdog (IWDG1)`. On the PC it only logs (no reset). |

The fault handlers log CFSR/HFSR and the stacked registers (on the log output chosen with `LOG_OUT`: the ST-LINK serial port by default, or the `semi`/`swo` consoles), then blink the red LED: 1 = HardFault, 2 = MemManage, 3 = BusFault, 4 = UsageFault. [Decoding a fault](console.md#decoding-a-fault) turns the dump into function and file:line.

Checking a fault demo end to end:
```sh
./build.sh DEMO=fault_div0
./build.sh openocd                      # terminal 1
./build.sh load h7-rtos                 # terminal 2
./build.sh uart --decode h7-rtos --allow-errors --expect 'UsageFault'
```

The same three faults need no rebuild: with the normal firmware, type `fault div0` (or `undef`, `invstate`) in the UART console (see [Shell commands](console.md#shell-commands)). They then fire in the console task, so the frame is on PSP like `fault_div0_task`:
```sh
./build.sh uart --decode h7-rtos --allow-errors --send 'fault div0\n' --expect 'UsageFault'
```

On the PC target the board demos log "not supported" and are skipped; `fpu_tasks` runs with a plain float.

Checking the watchdog demo (board):
```sh
./build.sh DEMO=watchdog h7-rtos
./build.sh load h7-rtos
./build.sh uart --expect 'independent watchdog'
```
Leave it running: after about 12 s it should reboot itself and the reset-cause line names IWDG1. Under GDB, IWDG1 is frozen while the core is halted (`DBGMCU->APB4FZ1`), so breakpoints do not trip it.
