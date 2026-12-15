# Debug: OpenOCD, GDB and log outputs

## Flow
1. `./build.sh openocd`: starts OpenOCD with its built-in `board/st_nucleo_h743zi.cfg` (ST-LINK on the Nucleo). GDB server on `localhost:3333`.
2. `./build.sh load <target>`: runs `arm-none-eabi-gdb --command=build/scons/<target>/flash.gdb build/scons/<target>/firmware.elf`.
3. `./build.sh debug <target>`: same with `debug.gdb`, but stays in `gdb -tui`. The script leaves the target running; press Ctrl-C to halt.
3b. **ST‑LINK on the Pi:** `./build.sh pi-openocd` then `./build.sh pi-debug <target>` — GDB on the PC, OpenOCD on `192.168.1.60:3333` ([Bench LAN](bench_lan.md)).
4. `./build.sh semi <target>` and `./build.sh swo <target>`: steps 1 and 2 plus a console in one terminal, for a `LOG_OUT=semi` or `LOG_OUT=swo` build. Each starts its own OpenOCD, flashes once port 3333 listens, and shows the output in the UART tool. See [Console](console.md#semihosting-console).

All of these are implemented in `run.sh`. `build.sh` forwards them with `BUILD_DIR=build/scons`, and `build/scons/run.sh` (installed by the build) can be used directly from any directory.
GDB is taken from `tools/gcc-arm-none-eabi-10.3-2021.10/bin/` and falls back to `arm-none-eabi-gdb` on `PATH`. Override it with `ARM_GCC_GDB`, or with `build.sh -g <gdb>` / `-t <toolchain bin dir>`.

There is one image per target, `firmware.elf`. `LOG_OUT` picks where its log output goes when it is built, and the build writes `build_info.txt` (`LOG_OUT=...`, `CLOCK=...`) next to it. `semi` and `swo` read that file and refuse an image built for another output. `loadsemi` and `debugsemi` are gone: build with `LOG_OUT=semi` and use `load`, `debug` or `semi`.

## Generated GDB scripts
Built from `src/bsp/h7/gdb/flash_template.gdb` and `src/bsp/h7/gdb/debug_template.gdb` by `target_h7.py`. `##Semihosting##` becomes `monitor arm semihosting enable` for a `LOG_OUT=semi` or `COVERAGE=1` build. `##Exit##` (flash template only) becomes `monitor exit` for a `LOG_OUT=uart` build without coverage and is empty otherwise. Gcov dumps use `coverage_dump.gdb` / `./build.sh coverage dump` (MCU packs an in-RAM bundle; GDB `dump binary memory` — no `semihosting_fileio`).
```
target remote localhost:3333
monitor reset init
load                         # GDB sends the ELF it was started with; OpenOCD erases and programs flash
monitor arm semihosting enable   # LOG_OUT=semi only
monitor reset halt
monitor resume
monitor exit                 # flash.gdb with LOG_OUT=uart only: also stops OpenOCD
detach                       # flash scripts only, from here
quit
```
With `LOG_OUT=semi` OpenOCD must keep running, because it answers every semihosting call. With `LOG_OUT=swo` it keeps running to capture the SWO pin.
`load` is used instead of `monitor flash write_image erase <path>` because OpenOCD resolves that path against its own working directory, so loading would break whenever OpenOCD was started outside the repo root.

## Where output goes
`printf` (newlib's `_write` in `syscalls.c`) and `log_write` (`src/services/log.c`) both call `log_output_write` (`src/services/log_output.c`), which passes the bytes to the driver chosen by `LOG_OUT`:

| `LOG_OUT` | Driver | Where it appears |
|---|---|---|
| `uart` (default) | `hal_usart_console` (`bsp/h7/drv/hal_usart.c`) | USART3 on PD8/PD9, the ST-LINK virtual COM port, 115200 8N1 |
| `cdc` | `hal_usb_cdc_console` (`bsp/h7/drv/hal_usb_cdc.c`) | Nucleo **user USB** CN13 (OTG FS + TinyUSB CDC ACM); no baud (USB packets) |
| `semi` | `hal_semihosting` (`bsp/h7/drv/hal_semihosting.c`) | Semihosting `SYS_WRITE` to `:tt`: the **OpenOCD** terminal |
| `swo` | `hal_swo` (`bsp/h7/drv/hal_swo.c`) | ITM stimulus port 0 on the SWO pin (PB3), 2 Mbit/s NRZ, captured by OpenOCD through the ST-LINK |

Only the selected driver is started, and the boot banner names it (`log output: CDC (user USB)` or `UART (ST-LINK VCP)`). The PC build has stand-ins that write to stdout. User USB still enumerates on H7 when `LOG_OUT=uart` (stack always started); the shell stays on USART3 until `LOG_OUT=cdc`.
`log_write` formats a whole line and hands it over in one call, skipping stdio buffering. Output before `log_output_init()` is dropped by the driver state check; the lamp test covers that window. If the driver fails to start, the red LED goes on.

The UART driver copies each buffer into a 1 KB ring in one go (interrupts off for a few microseconds) and `USART3_IRQHandler` sends it byte by byte. Lines from different tasks therefore never mix, which they did when every byte was sent by polling and a 1 ms tick could switch tasks mid-line. In handler mode or with interrupts masked (fault handlers, PendSV, critical sections) it drains the ring and sends by polling, so fault dumps still come out in order.
The semihosting driver doesn't need a ring: the core is halted for each call, so a line can't be interrupted. The SWO driver keeps interrupts off while it writes a buffer into the ITM, which takes about 10 µs per character at 2 Mbit/s (each one is a header byte plus the data byte on the pin).
`cpu_halt` calls `log_output_flush()` before stopping, so the last line gets out.

Bytes go out unchanged. The `LOG_*` macros end each line with `\r\n` in `log.c`; serial terminals need the CR to return to column 0. Open the port with `./build.sh uart` (logs and checks output, see [the UART tool](console.md#uart-tool)), gtkterm, or `screen /dev/ttyACM0 115200`.

## Semihosting without a debugger
Each semihosting call is a `BKPT 0xAB` that the debugger serves. Without a debugger attached it would HardFault, so `hal_semihosting` checks `DHCSR.C_DEBUGEN` first and fails to start instead (red LED on, no output). With a debugger attached but semihosting not enabled in OpenOCD, the core halts at the first log line; `flash.gdb` and `debug.gdb` enable it for a `LOG_OUT=semi` build.

## SWO setup
`hal_swo` enables the trace clocks in `DBGMCU_CR`, sets `DEMCR.TRCENA`, routes PB3 to AF0 (TRACESWO), enables port 0 in the SWO trace funnel, and programs the SWO unit for NRZ at `SystemCoreClock / baud`. That assumes the trace clock is the CPU clock (400 MHz with `CLOCK=pll400`, 64 MHz with `CLOCK=hsi`); the baud must divide it exactly. This is not yet tested on the board.

`swo` captures it with the ST-LINK (HLA mode) through an OpenOCD `swo` object on that SWO unit:
```
mmw 0x5C001004 0x00700000 0      # DBGMCU_CR: trace clocks on, so OpenOCD can read the unit
swo create fw.swo -dap stm32h7x.dap -ap-num 0 -baseaddr 0x5C003000
fw.swo configure -protocol uart -traceclk <traceclk> -pin-freq <swofreq> -output <fifo> -formatter off
fw.swo enable
```
The older `tpiu config internal ...` doesn't work on the H7: it picks the Cortex-M7 TPIU at `0xE0040000`, which has no UART (NRZ) output, and fails with "does not support protocol uart". `swo` passes the trace clock from `build_info.txt` and `SWO_FREQ` (default 2000000, must match `HAL_SWO_DEFAULT_BAUD`). With a CMSIS-DAP or J-Link adapter OpenOCD's own config already creates `stm32h7x.swo`; set `SWO_OPENOCD_CMD` to use it instead (`@FIFO@`, `@TRACECLK@` and `@SWOFREQ@` are filled in).
