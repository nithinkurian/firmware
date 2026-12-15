# STM32H743ZI Nucleo-144 (MB1137)

What the firmware uses on the board. Pin functions are in the board user manual UM1974 and the MB1137 schematic in [`docs/reference/nucleo-144/`](../../../docs/reference/nucleo-144/); the chip's registers are in RM0433 in [`docs/reference/stm32h7/`](../../../docs/reference/stm32h7/). Desk hardware (16 LEDs, DS1302, later buses): [Bench station pin map](../../../docs/guides/bench_station.md).

## Pins used
| Function | Pin | Code |
|---|---|---|
| LED LD1 (`YELLOW` role: heartbeat) | PB0 | `src/services/led.c` |
| LED LD2 (`BLUE` role: message received) | PB7 | `src/services/led.c` |
| LED LD3 (`RED` role: errors, fault code) | PB14 | `src/services/led.c` |
| User button B1, falling-edge interrupt (EXTI line 13) | PC13 | `src/services/led.c` (pin table), `src/bsp/h7/drv/hal_gpio.c` (interrupt) |
| USART3 TX / RX, AF7, to the ST-LINK virtual COM port | PD8 / PD9 | `src/bsp/h7/drv/hal_usart.c` |
| MCO2 clock output (`DEMO=mco2`), AF0 | PC9 (CN8 pin 4) | `src/bsp/h7/hal_demo.c` |
| SWD to the on-board ST-LINK | PA13 / PA14 | used by OpenOCD |
| SWO (TRACESWO, AF0) to the on-board ST-LINK, `LOG_OUT=swo` | PB3 | `src/bsp/h7/drv/hal_swo.c` |
| USB OTG FS DM / DP (user micro-USB CN13), AF10 | PA11 / PA12 | `src/bsp/h7/usb/` (TinyUSB CDC); UM1974 SB132/SB133 ON |
| Bench 16-LED morpho bank (GPIO stage 1) | see [Bench station](../../../docs/guides/bench_station.md) | `src/services/led.c` (pin table), `bench_leds.c`, shell `leds` |

The LED roles are named after their use, not their colour; check the colours on your board revision in UM1974. What each LED shows is in [Console](../../../docs/guides/console.md#leds).

## Clocks
Sources on the chip and board:
- HSI: internal RC, 64 MHz. The reset clock, and the one the firmware uses.
- HSE: external, 4-48 MHz (8 MHz from the ST-LINK MCO on the Nucleo). Not used yet.
- CSI 4 MHz, HSI48 48 MHz, LSI 32 kHz: internal RC oscillators. LSI clocks IWDG1 (`hal_watchdog.c`, ~2 s). HSI48 clocks USB2 OTG FS when CDC is used (`hal_clock_usb48_enable`).
- LSE: 32.768 kHz crystal. Not used yet.
- Three PLLs. PLL1 makes the system clock with `CLOCK=pll400`.

| `CLOCK=` | CPU | AXI/AHB | APB1-4 | Voltage scale |
|---|---|---|---|---|
| `hsi` | 64 MHz | 64 MHz | 64 MHz | VOS3 (reset) |
| `pll400` (default, not yet run on hardware) | 400 MHz | 200 MHz | 100 MHz | VOS1 |

PLL1 for `pll400`: HSI 64 MHz / M 4 = 16 MHz, × N 50 = 800 MHz VCO, / P 2 = 400 MHz. USART3 takes its kernel clock from HSI in both cases, so the baud rate setting doesn't change with the bus clocks. Details and the required order (voltage, flash wait states, PLL, prescalers, switch) are in `src/bsp/h7/hal_clock.c`.

## EXTI
The extended interrupt and event controller (EXTI) routes GPIO edges and other events to interrupts or wake-up events. Every event input can wake the CPU and raise an interrupt, an event, or both. The firmware uses line 13 for the user button: SYSCFG selects port C for that line, and `EXTI15_10_IRQHandler` in the GPIO driver (`drv/hal_gpio.c`) logs the press at debug level with the pin's name. The pins themselves are listed once, in the table in `led.c` that is the GPIO driver's config.
