# Drivers

Every driver goes through the same lifecycle, with the same states and the same status codes. The console UART and the board's GPIO pins use it today; semihosting and SWO output are meant to become drivers of the same kind, so the log output can be chosen between them (see the [roadmap](../roadmap.md#next)).

## Layers
```text
app/, services/        driver_init(&hal_usart_console, &config), driver_write(...), ...
                              |
services/driver.c      checks the state, calls the driver's operation, moves to the next state
                              |  driver_ops_t
bsp/<board>/hal_*.c    the operations: hardware work only (h7: registers; pc: stdout, logging)
                              |
bsp/h7/drivers/        register-level GPIO and USART code
```
The interface is `src/services/include/driver.h`. Each HAL header (`hal_usart.h`, `hal_gpio.h`) declares its driver instance, its config struct and its ioctl requests.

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

A call in the wrong state returns `DRIVER_ERR_STATE` and never reaches the driver. So a driver's `write` doesn't have to check whether it was started, and output before `serial_init()` is dropped by the state check rather than by a flag in the driver.

## Operations
| Operation | Called by | Notes |
|---|---|---|
| `init(drv, config)` | `driver_init` | `config` is the driver's own struct; `NULL` means its defaults. Sets up the hardware but leaves interrupts off. |
| `start(drv)` | `driver_start` | Interrupts on; the driver starts working. |
| `read`, `write(drv, buffer, length, done)` | `driver_read`, `driver_write` | Report the bytes moved in `*done`, also when they fail part way (`DRIVER_ERR_BUSY`, `DRIVER_ERR_HW`). |
| `ioctl(drv, request, arg)` | `driver_ioctl` | Driver-specific requests. Each driver numbers its own (`HAL_USART_IOCTL_*`); an unknown request returns `DRIVER_ERR_PARAM`. |
| `stop(drv)` | `driver_stop` | The state is already `READY` when it runs, so no new read or write starts. Finishes or drops what is in flight, interrupts off. |
| `deinit(drv)` | `driver_deinit` | Hardware back to reset. Always ends in `UNINIT`, so init can be retried. |

Any entry may be `NULL`. read, write and ioctl then return `DRIVER_ERR_UNSUPPORTED`; init, start, stop and deinit just change the state. The PC GPIO driver has no operations at all: driver.c tracks its state, and the pin functions check it, so they behave as on the board.

### Why ioctl, and its cost
`ioctl` is for controls only one kind of driver has: flushing the UART, reading its baud rate, later a pin's interrupt edge. A shared ops table can't name every such call, so they go through one entry with a request number and a `void *arg`. The price is type safety: the compiler can't check that `arg` points to what the request expects, so each request documents its argument type next to its number. Calls that are used often and have a clear type stay as normal functions: the GPIO pin functions (`hal_gpio_set_pin`, ...) are typed and cheaper than going through write or ioctl.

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
init, start, stop and deinit are for startup and shutdown code, one thread at a time: they change the state without a lock. read, write and ioctl only read the state, so they can be called from any task or handler, as far as the driver allows. The console UART allows it everywhere, including fault handlers, which is how fault dumps get out.

## The drivers
### Console UART: `hal_usart_console` (`hal_usart.h`)
| | h7 (`bsp/h7/hal_usart.c`) | pc (`bsp/pc/hal_usart.c`) |
|---|---|---|
| config | `hal_usart_config_t`: baud rate (`NULL` = 115200); BRR must be 16..65535 | baud kept for GET_BAUD only |
| init | USART3 8N1, PD8/PD9 AF7, IRQ priority | none |
| start | USART3 IRQ on | none |
| write | queue into the 1 KB ring for the TX interrupt; poll in handlers or with interrupts off | `write()` to stdout |
| ioctl | `HAL_USART_IOCTL_FLUSH` (send all queued bytes by polling; `cpu_halt` uses it), `HAL_USART_IOCTL_GET_BAUD` (`uint32_t *`) | same, FLUSH does nothing |
| stop | send what is queued, IRQ off | none |
| deinit | USART3 registers back to reset through RCC; the pins stay on the USART, idle high by pull-up | none |

Started by `serial_init()` (`services/serial.c`). newlib's `_write` (`bsp/h7/startup/syscalls.c`) calls `driver_write(&hal_usart_console, ...)`, so `printf` and every log line go through it.

### Board pins: `hal_gpio` (`hal_gpio.h`)
| | h7 (`bsp/h7/hal_gpio.c`) | pc (`bsp/pc/hal_gpio.c`) |
|---|---|---|
| init | LEDs PB0, PB7, PB14 as outputs (off before they become outputs), button PC13 on EXTI line 13, falling edge | none |
| start | EXTI15_10 IRQ on | none |
| stop | IRQ off, LEDs off | none |
| deinit | those pins back to analog, EXTI line 13 masked; only these pins, not the whole port | none |

Started by `led_init()` (`services/led.c`). `hal_gpio_set_pin`, `hal_gpio_clear_pin` and `hal_gpio_pin_read` do nothing (read false) unless the driver is running.

## Adding a driver
1. In the HAL header: a config struct if it needs one, the ioctl request numbers with their argument types, and `extern driver_t <name>;`.
2. In each board's `hal_*.c`: the operations as `static` functions, a `static const driver_ops_t`, and `DRIVER_DEFINE(<name>, "<short name>", &ops);`. Leave out what doesn't apply.
3. The user calls `driver_init` and `driver_start` once at startup and checks both results.
4. Add its fake to `test/test_driver.c` only if it adds rules to the lifecycle. The lifecycle itself is tested there, on the PC, with a fake driver.

## Tests
```sh
gcc -Wall -Wextra -Isrc/services/include test/test_driver.c src/services/driver.c -o /tmp/t && /tmp/t
```
Runs in CI. It checks every allowed and refused state change, error handling (failed init, start or stop; deinit from `RUNNING` with a failing stop), missing operations, and that refused calls never reach the driver.
