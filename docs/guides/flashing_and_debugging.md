# Flashing, debugging and semihosting

## Flow
1. `./build.sh openocd`: starts OpenOCD with its built-in `board/st_nucleo_h743zi.cfg` (ST-LINK on the Nucleo). GDB server on `localhost:3333`.
2. `./build.sh load <target>` or `loadsemi <target>`: runs `arm-none-eabi-gdb --command=build/scons/<target>/flash*.gdb <elf>`.
3. `./build.sh debug <target>` or `debugsemi <target>`: same, but stays in `gdb -tui`. The script leaves the target running; press Ctrl-C to halt.
4. `./build.sh semi <target>`: steps 1 and 2 for the semihosting image in one terminal. It starts OpenOCD with its output going into the UART tool (`scripts/uart.py --port -`), then flashes `firmware_semi.elf` with `flash_semi.gdb` once port 3333 listens. Colours, the `build/logs/semi_*.log` file, `--expect` and `--decode` work as with `uart`.

All of these are implemented in `run.sh`. `build.sh` forwards them with `BUILD_DIR=build/scons`, and `build/scons/run.sh` (installed by the build) can be used directly from any directory.
GDB is taken from `tools/gcc-arm-none-eabi-10.3-2021.10/bin/` and falls back to `arm-none-eabi-gdb` on `PATH`. Override it with `ARM_GCC_GDB`, or with `build.sh -g <gdb>` / `-t <toolchain bin dir>`.

## Generated GDB scripts
Built from `src/bsp/h7/gdb/flash_template.gdb` and `src/bsp/h7/gdb/debug_template.gdb` by `target_h7.py`. `##Semihosting##` becomes `monitor arm semihosting enable` for the `_semi` images and is empty otherwise. `##Exit##` (flash template only) becomes `monitor exit` for `flash.gdb` and is empty for `flash_semi.gdb`.
```
target remote localhost:3333
monitor reset init
load                         # GDB sends the ELF it was started with; OpenOCD erases and programs flash
monitor arm semihosting enable   # _semi only
monitor reset halt
monitor resume
monitor exit                 # flash.gdb only: also stops OpenOCD
detach                       # flash scripts only, from here
quit
```
`flash_semi.gdb` must not stop OpenOCD. Every semihosting call halts the core on `BKPT 0xAB` until OpenOCD serves it, so without OpenOCD the image stops at its first log line.
`load` is used instead of `monitor flash write_image erase <path>` because OpenOCD resolves that path against its own working directory, so loading would break whenever OpenOCD was started outside the repo root.

## Where output goes
| Build | `LOG_*` / `printf` | `serial_transmit` |
|---|---|---|
| `firmware.elf` (`--specs=nano.specs`, `syscalls.c`) | USART3: `_write` passes the buffer to `driver_write(&hal_usart_console, ...)`, which queues it for the TX interrupt | USART3 on PD8/PD9, the ST-LINK virtual COM port, 115200 8N1 |
| `firmware_semi.elf` (`--specs=rdimon.specs`) | Semihosting: appears in the **OpenOCD** terminal | USART3 as above |

`log_write` (`src/services/log.c`) formats a whole line and calls `write()`, which reaches the same `_write` as `printf` but skips stdio buffering.
Output before `serial_init()` is dropped in the normal build; the lamp test covers that window.
The console driver (`src/bsp/h7/hal_usart.c`) copies each buffer into a 1 KB ring in one go (interrupts off for a few microseconds) and `USART3_IRQHandler` sends it byte by byte. Lines from different tasks therefore never mix, which they did when every byte was sent by polling and a 1 ms tick could switch tasks mid-line. In handler mode or with interrupts masked (fault handlers, PendSV, critical sections) it drains the ring and sends by polling, so fault dumps still come out in order.
The semihosting image doesn't need this: the core is halted for each semihosting call, so a line can't be interrupted.
Bytes go out unchanged. The `LOG_*` macros end each line with `\r\n` in `log.c`, and raw `serial_transmit` strings carry their own; serial terminals need the CR to return to column 0. Open the port with `./build.sh uart` (logs and checks output, see [the UART tool](logs.md#uart-tool)), gtkterm, or `screen /dev/ttyACM0 115200`.

A semihosting image executes `BKPT 0xAB` for every I/O call. Without a debugger attached and semihosting enabled, it stops at the first log line. The x86 build writes straight to stdout; `initialise_monitor_handles()` is an empty stub there.
