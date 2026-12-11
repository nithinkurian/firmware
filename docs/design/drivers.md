# Drivers

Every driver goes through the same lifecycle, with the same states and the same status codes: the console UART, semihosting, SWO and the board's GPIO pins. The three output drivers are interchangeable, so the log output is chosen at build time with `LOG_OUT=uart|semi|swo`.

## Layers
```text
app/, services/        driver_init(&hal_usart_console, &config), driver_write(...), ...
                              |
services/driver.c      checks the state, calls the driver's operation, moves to the next state
                              |  driver_ops_t
bsp/<board>/hal_*.c    the drivers: one instance each, its state, its operations (pc: stdout, logging)
                              |
bsp/h7/ll/             low-level register helpers: ll_gpio, ll_usart, ll_nvic; no state, no lifecycle
                              |
bsp/h7/include/        register definitions: stm32h743xx.h (the chip), cortexm7.h (the core), reg_bits.h
```
The interface is `src/services/include/driver.h`. Each HAL header (`hal_usart.h`, `hal_semihosting.h`, `hal_swo.h`, `hal_gpio.h`) declares its driver instance, its config struct and its ioctl requests.

The lifecycle belongs to a device: something that is set up once, runs, stops and is torn down, like "the console UART" or "the board's pins". The helpers in `ll/` are below that level. `ll_gpio_init()` configures one pin and `ll_usart_init()` one USART, and neither remembers anything, like ST's LL library. Giving them states of their own would only repeat what the driver above them already tracks. Only a few peripherals have an `ll_` file: the ones more than one driver uses (GPIO pins for the UART, SWO, the pin driver and MCO2; the NVIC) or whose setup is long (USART frame format). A driver that is the only user of a few registers writes them itself (SWO, semihosting, the clock in `hal_clock.c`).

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
| `hal_usart_console` | yes | yes | no: receive isn't written yet (roadmap: UART receive and a command shell) | yes | FLUSH, GET_BAUD | yes | yes |
| `hal_semihosting` | yes | nothing to do | no: output only | yes | FLUSH | nothing to do | nothing to undo |
| `hal_swo` | yes | yes | no: SWO is output only | yes | FLUSH, GET_BAUD | yes | yes |
| `hal_gpio` | yes | yes | no: pins have typed functions | no: same | none yet | yes | yes |

GPIO has no `read` or `write` because those move a stream of bytes (a buffer and a length), and a pin is one bit. `hal_gpio_set(index)`, `hal_gpio_clear(index)` and `hal_gpio_read(index)` say what they do and can't be handed the wrong buffer.

### Console UART: `hal_usart_console` (`hal_usart.h`)
| | h7 (`bsp/h7/hal_usart.c`) | pc (`bsp/pc/hal_usart.c`) |
|---|---|---|
| config | `hal_usart_config_t`: baud rate (`NULL` = 115200); BRR must be 16..65535 | baud kept for GET_BAUD only |
| init | USART3 8N1, PD8/PD9 AF7, IRQ priority | none |
| start | USART3 IRQ on | none |
| write | queue into the 1 KB ring for the TX interrupt; poll in handlers or with interrupts off | `write()` to stdout |
| ioctl | `DRIVER_IOCTL_FLUSH` (send all queued bytes by polling), `HAL_USART_IOCTL_GET_BAUD` (`uint32_t *`) | same, FLUSH does nothing |
| stop | send what is queued, IRQ off | none |
| deinit | USART3 registers back to reset through RCC; the pins stay on the USART, idle high by pull-up | none |

### Semihosting: `hal_semihosting` (`hal_semihosting.h`)
| | h7 (`bsp/h7/hal_semihosting.c`) | pc (`bsp/pc/hal_semihosting.c`) |
|---|---|---|
| config | none (`NULL`) | none |
| init | fails with `DRIVER_ERR_HW` unless a debugger is attached (`DHCSR.C_DEBUGEN`), because `BKPT` would HardFault; then `SYS_OPEN` of `:tt` for writing (the debugger's console) | none |
| write | `SYS_WRITE` to that handle (`BKPT 0xAB`; the core halts while OpenOCD prints the buffer) | `write()` to stdout |
| ioctl | `DRIVER_IOCTL_FLUSH`: nothing is queued | same |

The calls are made directly, with r0 = operation and r1 = argument block, so newlib's rdimon (and its `--specs=rdimon.specs` image) isn't needed.

### SWO: `hal_swo` (`hal_swo.h`)
| | h7 (`bsp/h7/hal_swo.c`) | pc (`bsp/pc/hal_swo.c`) |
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

### GPIO pins: `hal_gpio` (`hal_gpio.h`)
| | h7 (`bsp/h7/hal_gpio.c`) | pc (`bsp/pc/hal_gpio.c`) |
|---|---|---|
| config | `hal_gpio_config_t`: a table of `hal_gpio_pin_t` (name, port, pin, mode, pull), up to 16 pins; required. Refused: bad port, pin, mode or pull, or two interrupt pins on one EXTI line. | same checks (`hal_gpio_config_valid`, shared in the header) |
| init | each pin as the table says; outputs low before they become outputs; interrupt pins on their EXTI line | keeps the table, for the names |
| start | the EXTI interrupts of the interrupt pins on | none |
| stop | those interrupts off, outputs low | none |
| deinit | the table's pins back to analog, their EXTI lines masked; only these pins, not the whole port | forgets the table |

The EXTI interrupt handlers are here too: they clear each pending line and log the pin's name at debug level (`gpio : BUTTON edge (EXTI line 13)`). On the PC, `hal_gpio_set` and `hal_gpio_clear` log `gpio : YELLOW on` and `off`.

Started by `led_init()` (`services/led.c`), whose table is the only place the board's LED and button pins are written down. The LEDs sit at their `led_t` index, so `turn_on_led(RED)` is `hal_gpio_set(RED)`; the user button comes after them. The pin functions do nothing (read false) unless the driver is running, and for an index outside the table or a pin of the wrong kind (`hal_gpio_set` on an input).

## Adding a driver
1. In the HAL header: a config struct if it needs one, the ioctl request numbers with their argument types, and `extern driver_t <name>;`.
2. In each board's `hal_*.c`: the operations as `static` functions, a `static const driver_ops_t`, and `DRIVER_DEFINE(<name>, "<short name>", &ops);`. Leave out what doesn't apply. On h7, use the `ll_` helpers for pins and interrupts, and add any new register addresses to `include/stm32h743xx.h` or `include/cortexm7.h` with an offset check, not to the driver.
3. The user calls `driver_init` and `driver_start` once at startup and checks both results.
4. Add the file to `src/bsp/<board>/lib_bsp_<board>.py` for every board.
5. Add its fake to `test/test_driver.c` only if it adds rules to the lifecycle. The lifecycle itself is tested there, on the PC, with a fake driver.

## Tests
```sh
gcc -Wall -Wextra -Isrc/services/include test/test_driver.c src/services/driver.c -o /tmp/t && /tmp/t
```
Runs in CI. It checks every allowed and refused state change, error handling (failed init, start or stop; deinit from `RUNNING` with a failing stop), missing operations, and that refused calls never reach the driver.
