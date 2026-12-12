# Drivers

Every driver goes through the same lifecycle, with the same states and the same status codes: the console UART, semihosting, SWO and the board's GPIO pins. The three output drivers are interchangeable, so the log output is chosen at build time with `LOG_OUT=uart|semi|swo`.

## Layers
```text
app/, services/        driver_init(&hal_usart2, &config), driver_write(...), ...
                              |
services/driver.c      checks the state, calls the driver's operation, moves to the next state
                              |  driver_ops_t
bsp/<board>/drv/       the drivers: one instance each, its state, its operations (pc: stdout, logging)
                              |
bsp/h7/gpio_pins.c     pin setup shared by the drivers and hal_demo.c; no state, no lifecycle
                              |
bsp/h7/include/        register definitions: stm32h743xx.h (the chip, NVIC helpers), cortexm7.h (the core), reg_bits.h
```
The interface is `src/services/include/driver.h`. Each driver header (`drv/hal_usart.h`, `drv/hal_semihosting.h`, `drv/hal_swo.h`, `drv/hal_gpio.h`) declares its driver instance, its config struct and its ioctl requests.

### Drivers and HAL services
The HAL has two kinds of files, and the folder tells them apart:

| Kind | Headers | Board code | Has |
|---|---|---|---|
| Driver | `src/bsp/include/drv/hal_*.h`: usart, semihosting, swo, gpio | `src/bsp/<board>/drv/` | a `driver_t` (`DRIVER_DEFINE`) and the lifecycle below; used through `driver_*()` plus typed functions where they help (`hal_gpio_set`) |
| HAL service | `src/bsp/include/hal_*.h`: cpu, clock, board, processor_faults, demo | `src/bsp/<board>/hal_*.c` | plain functions, no state machine |

Code includes a driver header as `"drv/hal_usart.h"`, so the kind also shows at every include. The lifecycle belongs to a device: something that is set up, runs, may be stopped and torn down, and moves data or owns pins, like "the console UART" or "the board's pins". The services aren't like that. The clock setup and the fault enable run once and nothing undoes them, the board functions are queries, and `hal_cpu.h` is the RTOS port (interrupts, SysTick, context switch). A stop or deinit for them would be fake.

### Below the drivers
Each driver writes its own registers. The only code shared under them is:
- `gpio_pins.c`: `gpio_pin_init()` configures one pin and remembers nothing. Four places need pins in a given mode (the GPIO driver, USART3 on PD8/PD9, SWO on PB3, MCO2 on PC9), and the register order matters (pull, speed and alternate function before MODER, or an AF pin glitches), so it is written once. Reading, writing and EXTI are only done by the GPIO driver, so they are in `drv/hal_gpio.c`.
- `nvic_enable_irq`, `nvic_disable_irq`, `nvic_set_priority`: inline in `include/stm32h743xx.h`, next to the IRQ numbers and priorities they take.

A peripheral that one driver uses has no helper file: USART3, ITM/TPIU (SWO), the debug registers (semihosting), RCC/PWR/flash (`hal_clock.c`).

Register addresses and layouts are only in `include/`; each struct's offsets are checked by `_Static_assert` against the manual, so a wrong reserved gap fails the build. Bit meanings that one file uses are defined in that file, next to the code that needs them.

## States
```text
UNINIT --init(config)--> READY --start--> RUNNING
   ^                     |  ^               |
   |                     |  +-----stop------+
   +--------deinit-------+-------deinit-----+   (from RUNNING it stops first)
```

| State | Meaning | Allowed |
|---|---|---|
| `UNINIT` | Not set up. A `driver_t` starts here. | init |
| `READY` | Configured, not running | start, ioctl, deinit |
| `RUNNING` | Working | read, write, ioctl, stop, deinit |
| `ERROR` | init, start or stop failed | deinit, then init again |

A call in the wrong state returns `DRIVER_ERR_STATE` and never reaches the driver. So a driver's `write` doesn't have to check whether it was started, and output before `log_output_init()` is dropped by the state check rather than by a flag in the driver.

## Operations
| Operation | Called by | Notes |
|---|---|---|
| `init(drv, config)` | `driver_init` | `config` is the driver's own struct; `NULL` means its defaults. Sets up the hardware but leaves interrupts off. |
| `start(drv)` | `driver_start` | Interrupts on; the driver starts working. |
| `read`, `write(drv, buffer, length, done)` | `driver_read`, `driver_write` | Report the bytes moved in `*done`, also when they fail part way (`DRIVER_ERR_BUSY`, `DRIVER_ERR_HW`). |
| `ioctl(drv, request, arg)` | `driver_ioctl` | Controls. Requests every driver may answer are in `driver.h` (`DRIVER_IOCTL_FLUSH`: send everything queued, `arg` unused). A driver numbers its own from `DRIVER_IOCTL_DRIVER_BASE` (`HAL_USART_IOCTL_GET_BAUD`, ...). An unknown request returns `DRIVER_ERR_PARAM`. |
| `stop(drv)` | `driver_stop` | The state is already `READY` when it runs, so no new read or write starts. Finishes or drops what is in flight, interrupts off. |
| `deinit(drv)` | `driver_deinit` | Hardware back to reset. Always ends in `UNINIT`, so init can be retried. |

Any entry may be `NULL`. read, write and ioctl then return `DRIVER_ERR_UNSUPPORTED`; init, start, stop and deinit just change the state. The PC GPIO driver has no operations at all: driver.c tracks its state, and the pin functions check it, so they behave as on the board.

### Why ioctl, and its cost
`ioctl` is for controls not every driver has: flushing an output, reading a baud rate, later a pin's interrupt edge. A shared ops table can't name every such call, so they go through one entry with a request number and a `void *arg`. The price is type safety: the compiler can't check that `arg` points to what the request expects, so each request documents its argument type next to its number. Calls that are used often and have a clear type stay as normal functions: the GPIO pin functions (`hal_gpio_set`, ...) are typed and cheaper than going through write or ioctl.

## Status codes
| Code | Meaning |
|---|---|
| `DRIVER_OK` | Done |
| `DRIVER_ERR_PARAM` | NULL pointer, bad config value, unknown ioctl request |
| `DRIVER_ERR_STATE` | Not allowed in the current state |
| `DRIVER_ERR_UNSUPPORTED` | The driver has no such operation |
| `DRIVER_ERR_BUSY` | Can't take it now; try again |
| `DRIVER_ERR_TIMEOUT` | The hardware didn't finish in time |
| `DRIVER_ERR_HW` | The hardware reported an error |

`driver_status_name()` and `driver_state_name()` give the names for log lines.

## Threads and interrupts
init, start, stop and deinit are for startup and shutdown code, one thread at a time: they change the state without a lock. read, write and ioctl only read the state, so they can be called from any task or handler, as far as the driver allows. The three output drivers allow it everywhere, including fault handlers, which is how fault dumps get out.

## The drivers
Which operations each one has, and why the others are missing:

| Driver | init | start | read | write | ioctl | stop | deinit |
|---|---|---|---|---|---|---|---|
| `hal_usart1` .. `hal_uart8` (console: `hal_usart_console`) | yes | yes | yes (the instances with a receive buffer) | yes | FLUSH, GET_BAUD, GET_ERRORS, CLEAR_ERRORS, RX_AVAILABLE | yes | yes |
| `hal_semihosting` | yes | nothing to do | no: output only | yes | FLUSH | nothing to do | nothing to undo |
| `hal_swo` | yes | yes | no: SWO is output only | yes | FLUSH, GET_BAUD | yes | yes |
| `hal_gpio` | yes | yes | no: pins have typed functions | no: same | none yet | yes | yes |

GPIO has no `read` or `write` because those move a stream of bytes (a buffer and a length), and a pin is one bit. `hal_gpio_set(index)`, `hal_gpio_clear(index)` and `hal_gpio_read(index)` say what they do and can't be handed the wrong buffer.

### USART/UART ports: `hal_usart1`, `hal_usart2`, `hal_usart3`, `hal_uart4`, `hal_uart5`, `hal_usart6`, `hal_uart7`, `hal_uart8` (`drv/hal_usart.h`)
One driver instance per peripheral, all sharing the same operations. Each instance's data (registers, RCC bits, IRQ number, default pins and buffer, transmit ring, baud rate, timeout, error counters) is a `usart_t` reached through `drv->ctx` (`DRIVER_DEFINE_CTX`), so several ports can run at once without sharing a buffer.

`hal_usart_console` is a `driver_t *` to the instance the board wires to the PC: `hal_usart3` (PD8/PD9 to the ST-LINK virtual COM port) on both boards. The log output uses it with `LOG_OUT=uart`. To move the console, point it at another instance in `bsp/h7/drv/hal_usart.c` and give that instance default pins and a default ring there.

Every config field's 0 or `NULL` means its default, so a `NULL` config, or one that sets only what differs, works:

```c
static uint8_t tx[256];
static const hal_usart_pins_t pins = { .tx = {PORT_D, 5, 7}, .rx = {PORT_D, 6, 7} };
static const hal_usart_config_t cfg = { .baud_rate = 921600, .pins = &pins,
                                        .tx_buffer = tx, .tx_buffer_size = sizeof tx,
                                        .irq_priority = 12, .write_timeout_ms = 50 };
driver_init(&hal_usart2, &cfg);
```

| Field | 0 / `NULL` means | Otherwise |
|---|---|---|
| `baud_rate` | 115200 | bit/s, see the limits below |
| `pins` | the instance's default pins (only USART3) | TX and RX: port, pin, AF number from the datasheet |
| `tx_buffer`, `tx_buffer_size` | the instance's default buffer (only USART3, 1 KB) | the caller's static buffer, a power of two of at least 16 bytes; it must stay valid until deinit. The other instances have no buffer of their own, so an unused one costs no RAM. |
| `irq_priority` | 14 (`HAL_USART_DEFAULT_PRIORITY`), above SysTick and PendSV | 1..15, per instance |
| `write_timeout_ms` | write waits until everything is queued | the longest write waits for room in a full ring, in total; then `DRIVER_ERR_TIMEOUT` with `done` = bytes queued |
| `rx_buffer`, `rx_buffer_size` | the instance's default receive buffer (only USART3, 256 bytes), or no receive: bytes are dropped and `read` returns `DRIVER_ERR_UNSUPPORTED` | the caller's static buffer, a power of two of at least 16 bytes, valid until deinit |
| `read_timeout_ms` | read never waits: it returns what has arrived, `done` = 0 when nothing did | read waits up to this long for the first byte (polling, so it keeps the CPU busy), then `DRIVER_ERR_TIMEOUT` |
| `on_receive`, `on_receive_arg` | nothing is told when bytes arrive | called from the interrupt each time it stores at least one byte, with `on_receive_arg`: keep it short and use only calls allowed in an ISR, such as `notify_task_setbit_from_isr` |
| `oversampling_8` | oversampling by 16 | oversampling by 8, needed above 4 Mbit/s; samples each bit half as often, so it tolerates less clock difference and noise |

Init refuses (`DRIVER_ERR_PARAM`) a baud rate out of range, missing or invalid pins or buffer, a buffer size that isn't a power of two, and a priority above 15.

**Baud rate limits.** The kernel clock is HSI, 64 MHz, for every instance (`hal_clock.c` sets both selector fields, USART16SEL and USART234578SEL), so the limits don't depend on `CLOCK=`. USARTDIV = 64 MHz / baud by 16, or 128 MHz / baud by 8, rounded to the nearest, must be 16..65535:

| Oversampling | Lowest | Highest |
|---|---|---|
| by 16 (default) | 977 bit/s | 4 Mbit/s |
| by 8 | 1954 bit/s | 8 Mbit/s |

Exact rates have no error (for example 1, 2 and 4 Mbit/s by 16, 8 Mbit/s by 8); 115200 is 0.08% off. The chip itself allows 12.5 Mbit/s, but only with a 100 MHz kernel clock, which would tie the baud rate to the bus clocks. The console on USART3 goes through the ST-LINK/V2-1's USB-serial bridge, which is known to carry up to 2 Mbit/s; `BAUD=3000000` and `4000000` build with a warning (`baud_untested` in `SConstruct`), to try on the board or with another adapter on the pins. The boot banner prints the rate (`log output: uart at 115200 baud`, from `HAL_USART_IOCTL_GET_BAUD`).

**Line errors.** The receiver is on, with the error interrupts (CR3.EIE for framing, noise and overrun, CR1.PEIE for parity). The handler counts each flag and clears it through ICR; `HAL_USART_IOCTL_GET_ERRORS` reads the counters (`hal_usart_errors_t`), `HAL_USART_IOCTL_CLEAR_ERRORS` zeroes them. A byte with a framing, noise or parity error is still stored; the counter says something was wrong.

**Receive.** The interrupt moves bytes from the RX FIFO into the instance's receive ring. It comes when the FIFO is half full (CR3.RXFTIE, RXFTCFG at half) or when the line has been quiet for 20 bit times after a byte (the receiver timeout: CR2.RTOEN, RTOR, CR1.RTOIE), so a short message doesn't wait in the FIFO for more bytes. A byte that finds the ring full is dropped and counted (`rx_dropped`): read more often, or give a bigger `rx_buffer`. `read` copies what has arrived, up to `length`, and empties the FIFO itself first (with interrupts off), so it also works in handlers and critical sections. It doesn't wait unless `read_timeout_ms` is set, and that wait polls. A task should rather read with no timeout and, when nothing has come, sleep until `on_receive` wakes it. The console task in `app/main.c` does this: `log_output_on_receive()` installs a callback that calls `notify_task_setbit_from_isr(console, CONSOLE_INPUT)`, and the task sleeps in `notify_task_wait()` (for at most 1 s, so a byte that arrives between its read and its wait costs at most that). The CPU isn't used while nothing is typed, and a line is answered as soon as the receiver timeout fires. `HAL_USART_IOCTL_RX_AVAILABLE` says how many bytes are waiting. Bytes are stored unchanged: `\r` and `\n` arrive as sent.

**Hardware FIFOs.** Every instance has a 16-byte TX FIFO and a 16-byte RX FIFO, always on (CR1.FIFOEN, set while UE is 0).
- Transmit: the interrupt is the TX FIFO threshold (CR3.TXFTIE with TXFTCFG at half), not "transmit register empty". When the FIFO is down to 8 bytes the handler fills it from the ring until it is full, so one interrupt sends about 8 bytes instead of 1. At 2 Mbit/s that is about 25,000 interrupts a second instead of 200,000, and the line keeps going while the handler is late by up to 8 byte times.
- Receive: up to 16 bytes wait in the FIFO before an overrun, so the handler can be late by 16 byte times instead of one (80 us instead of 5 us at 2 Mbit/s, 1.4 ms at 115200). The handler empties the FIFO in one go; the PE/FE/NE flags in ISR belong to the byte at the front, so they are counted before RDR takes it.
- With `tx_dma` (USART3 only; the console sets it from `UART_DMA=`, default on) the TX FIFO interrupt isn't used: DMA1 stream 0 copies the ring into TDR whenever the FIFO has room (CR3.DMAT), one transfer per contiguous piece of the ring, and its transfer complete interrupt starts the next. Handlers, critical sections, flush and stop stop the stream and poll from where it got to. The ring must be outside the DTCM and ITCM (init refuses it otherwise); after a DMA transfer error the instance goes back to the interrupt. With `rx_dma` (also set by `UART_DMA=1`) DMA1 stream 1 copies every received byte into the receive ring in circular mode; `rx_head` is read from the stream, and the half ring, full ring and receiver timeout interrupts call `on_receive`. A full ring there loses the oldest unread bytes (counted in `rx_dropped`), not the newest. `HAL_USART_IOCTL_DMA` says which directions use DMA, and the boot banner's log-output line adds `, tx and rx by DMA`. How it works and how to look at it in GDB: [DMA](dma.md).
- Flush and stop wait for TC (transmission complete) after the ring is empty, because the FIFO may still hold 16 bytes: `cpu_halt` and deinit don't cut off the end of a fault message. A polled write only waits until its last byte is in the FIFO.

| | h7 (`bsp/h7/drv/hal_usart.c`) | pc (`bsp/pc/drv/hal_usart.c`) |
|---|---|---|
| config | as above | `baud_rate` (for GET_BAUD), `read_timeout_ms` and `on_receive`, per instance; the rest is ignored |
| init | the USART's clock, 8N1, the FIFOs, oversampling, the receive and error interrupts, the transmitter, then the pins, then the receiver (so a low RX input before the pin is connected isn't read as a byte), IRQ priority | none |
| start | the USART's IRQ on | the console instance starts a reader thread on stdin (once): it stores into a 256-byte ring, counts `rx_dropped` when full, then calls `on_receive`, as the interrupt does; it ends at end of file. The other instances receive nothing |
| read | copy from the receive ring (the RX FIFO emptied first); wait for the first byte only with `read_timeout_ms` | copy from the ring; waits only with `read_timeout_ms` (on a condition variable the reader signals) |
| write | queue into the instance's ring for the TX interrupt (or the DMA stream), waiting at most `write_timeout_ms` for room; poll in handlers or with interrupts off | `write()` to stdout, every instance; never waits |
| ioctl | `DRIVER_IOCTL_FLUSH` (send all queued bytes by polling and wait until the last one is on the line), `HAL_USART_IOCTL_GET_BAUD` (`uint32_t *`), `GET_ERRORS` (`hal_usart_errors_t *`), `CLEAR_ERRORS` | same, plus RX_AVAILABLE; FLUSH does nothing, only `rx_dropped` counts |
| stop | send what is queued and wait for TC, IRQ off | none |
| deinit | the USART's registers back to reset through RCC; the pins stay on the USART, idle high by pull-up; the caller's buffer is free again | none |

Not implemented yet: a `read_timeout_ms` wait that sleeps (the driver doesn't use the RTOS; use `on_receive` instead), other frame formats, flow control, DMA for the other instances, LPUART1. Nothing checks that two instances aren't given the same pins.

### Semihosting: `hal_semihosting` (`drv/hal_semihosting.h`)
| | h7 (`bsp/h7/drv/hal_semihosting.c`) | pc (`bsp/pc/drv/hal_semihosting.c`) |
|---|---|---|
| config | none (`NULL`) | none |
| init | fails with `DRIVER_ERR_HW` unless a debugger is attached (`DHCSR.C_DEBUGEN`), because `BKPT` would HardFault; then `SYS_OPEN` of `:tt` for writing (the debugger's console) | none |
| write | `SYS_WRITE` to that handle (`BKPT 0xAB`; the core halts while OpenOCD prints the buffer) | `write()` to stdout |
| ioctl | `DRIVER_IOCTL_FLUSH`: nothing is queued | same |

The calls are made directly, with r0 = operation and r1 = argument block, so newlib's rdimon (and its `--specs=rdimon.specs` image) isn't needed.

### SWO: `hal_swo` (`drv/hal_swo.h`)
| | h7 (`bsp/h7/drv/hal_swo.c`) | pc (`bsp/pc/drv/hal_swo.c`) |
|---|---|---|
| config | `hal_swo_config_t`: baud rate (`NULL` = `HAL_SWO_DEFAULT_BAUD`, 2 Mbit/s); `SystemCoreClock` must be a whole multiple of it, at most 8192 times | baud kept for GET_BAUD only |
| init | trace clocks (`DBGMCU_CR`), `DEMCR.TRCENA`, PB3 as TRACESWO (AF0), SWO funnel port 0, SWO unit NRZ with its prescaler, ITM on with trace bus ID 1 | none |
| start | ITM stimulus port 0 enabled | none |
| write | each byte into stimulus port 0, interrupts off for the whole buffer so lines don't mix; `DRIVER_ERR_TIMEOUT` if the ITM stops taking bytes | `write()` to stdout |
| ioctl | `DRIVER_IOCTL_FLUSH` (wait until the ITM FIFO takes more), `HAL_SWO_IOCTL_GET_BAUD` (`uint32_t *`) | same |
| stop | wait for the FIFO, port 0 off | none |
| deinit | ITM off, PB3 back to analog | none |

Not yet tested on the board; the prescaler assumes the trace clock is the CPU clock.

### The log output: `log_output.h`
`services/log_output.c` picks one of the three output drivers from the `LOG_OUT_*` define that `SConstruct` passes, and nothing else refers to them:

| Function | Does |
|---|---|
| `log_output_init()` | `driver_init(drv, NULL)` and `driver_start`; false if either fails (`main` turns the red LED on) |
| `log_output_write(buffer, length)` | `driver_write`; used by `log_write` (`services/log.c`) and newlib's `_write` (`bsp/h7/startup/syscalls.c`, so `printf` too) |
| `log_output_flush()` | `DRIVER_IOCTL_FLUSH`; `cpu_halt` calls it so the last line gets out |
| `log_output_name()` | `"uart"`, `"semi"` or `"swo"`, for the boot banner |

The build only links the driver that is used: the others' code is in the library, but nothing references it.

### GPIO pins: `hal_gpio` (`drv/hal_gpio.h`)
| | h7 (`bsp/h7/drv/hal_gpio.c`) | pc (`bsp/pc/drv/hal_gpio.c`) |
|---|---|---|
| config | `hal_gpio_config_t`: a table of `hal_gpio_pin_t` (name, port, pin, mode, pull), up to 16 pins; required. Refused: bad port, pin, mode or pull, or two interrupt pins on one EXTI line. | same checks (`hal_gpio_config_valid`, shared in the header) |
| init | each pin as the table says; outputs low before they become outputs; interrupt pins on their EXTI line | keeps the table, for the names |
| start | the EXTI interrupts of the interrupt pins on | none |
| stop | those interrupts off, outputs low | none |
| deinit | the table's pins back to analog, their EXTI lines masked; only these pins, not the whole port | forgets the table |

The EXTI interrupt handlers are here too: they clear each pending line and log the pin's name at debug level (`gpio : BUTTON edge (EXTI line 13)`). On the PC, `hal_gpio_set` and `hal_gpio_clear` log `gpio : YELLOW on` and `off`.

Started by `led_init()` (`services/led.c`), whose table is the only place the board's LED and button pins are written down. The LEDs sit at their `led_t` index, so `turn_on_led(RED)` is `hal_gpio_set(RED)`; the user button comes after them. The pin functions do nothing (read false) unless the driver is running, and for an index outside the table or a pin of the wrong kind (`hal_gpio_set` on an input).

## Adding a driver
1. In `src/bsp/include/drv/hal_<name>.h`: a config struct if it needs one, the ioctl request numbers with their argument types, and `extern driver_t <name>;`.
2. In each board's `drv/hal_<name>.c`: the operations as `static` functions, a `static const driver_ops_t`, and `DRIVER_DEFINE(<name>, "<short name>", &ops);`, or for a peripheral with several instances one `DRIVER_DEFINE_CTX` per instance with its data in `ctx` (see `drv/hal_usart.c`). Leave out what doesn't apply. On h7, use `gpio_pin_init()` for pins and the `nvic_*` helpers for interrupts, and add any new register addresses to `include/stm32h743xx.h` or `include/cortexm7.h` with an offset check, not to the driver.
3. The user calls `driver_init` and `driver_start` once at startup and checks both results.
4. Add the file to `src/bsp/<board>/lib_bsp_<board>.py` for every board.
5. Add its fake to `test/test_driver.c` only if it adds rules to the lifecycle. The lifecycle itself is tested there, on the PC, with a fake driver.

## Tests
```sh
gcc -Wall -Wextra -Isrc/services/include test/test_driver.c src/services/driver.c -o /tmp/t && /tmp/t
```
Runs in CI. It checks every allowed and refused state change, error handling (failed init, start or stop; deinit from `RUNNING` with a failing stop), missing operations, and that refused calls never reach the driver.
