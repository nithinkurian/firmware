# Bench station pin map

Concrete Nucleo-H743ZI wiring for the [bench station track](../roadmap.md#bench-station-hardware-learning-track). Write this down before stacking the LCD shield or flying wires. Stage 1 GPIO (`leds`) is in firmware; hardware needs **soldered male headers on CN11/CN12** (bare holes will not hold Duponts). Buying guide, bring-up tests, and desk layout: same roadmap section.

Inventory and stage order: [Roadmap — Bench station](../roadmap.md#bench-station-hardware-learning-track). Pins the firmware already owns: [Board (Nucleo-H743ZI)](../../src/bsp/h7/board.md). Connector tables: UM1974 Table 20 (ST Zio / Arduino) and Table 21 (ST morpho CN11/CN12) in [`docs/reference/nucleo-144/`](../reference/nucleo-144/).

## Wiring cautions
- **CN11/CN12:** solder 2.54 mm male pin headers before morpho wiring (LEDs, DS1302).
- Shield **A0**: the button ladder can put 5 V on the ADC. Power the ladder from **3.3 V** or add a divider before PA3.
- Shield **D10**: leave as input on many of these shields (backlight short if driven high).
- The LCD shield owns Arduino **D4–D10** and **A0**. Put the 16 LEDs and DS1302 on **morpho** (CN11/CN12), not those Arduino pins.
- Uno always through the level shifter; M5StickC, DS1302, and the MPU IMU are 3.3 V direct.

## Firmware already uses (do not reassign)
| MCU pin | Why |
|---|---|
| PB0, PB7, PB14 | Nucleo user LEDs LD1–LD3 |
| PC13 | User button B1 |
| PD8, PD9 | ST-LINK VCP USART3 |
| PB3 | SWO (`LOG_OUT=swo`) |
| PA13, PA14 | SWD |
| PC9 | `DEMO=mco2` |
| PC14, PC15 | LSE crystal (stage 3 internal RTC) |

## LCD keypad shield (Arduino Uno footprint on Zio)
HD44780 + button ladder. Connector names match UM1974 Table 20.

| Shield | Arduino | Zio | MCU |
|---|---|---|---|
| RS | D8 | CN7 pin 20 | PF12 |
| E | D9 | CN7 pin 18 | PD15 |
| DB4 | D4 | CN10 pin 8 | PF14 |
| DB5 | D5 | CN10 pin 6 | PE11 |
| DB6 | D6 | CN10 pin 4 | PE9 |
| DB7 | D7 | CN10 pin 2 | PF13 |
| backlight / CS | D10 | CN7 pin 16 | PD14 (input only; do not drive high) |
| buttons | A0 | CN9 pin 1 | PA3 (ADC12_IN15) |

## 16 LED array (morpho)
Direct GPIO with series **220–470 Ω** (~5 mA each). Bit **0 = LSB** for a future binary clock / bar. Prefer MCU as push-pull source through the resistor to LED anode, cathode to GND (or the reverse sink scheme — keep all 16 consistent).

| Bit | MCU | Morpho |
|---|---|---|
| 0 | PE1 | CN11 pin 61 |
| 1 | PE3 | CN11 pin 47 |
| 2 | PE4 | CN11 pin 48 |
| 3 | PE5 | CN11 pin 50 |
| 4 | PE6 | CN11 pin 62 |
| 5 | PG0 | CN11 pin 59 |
| 6 | PG1 | CN11 pin 58 |
| 7 | PG2 | CN11 pin 42 |
| 8 | PG3 | CN11 pin 44 |
| 9 | PG8 | CN12 pin 66 |
| 10 | PG10 | CN11 pin 66 |
| 11 | PG12 | CN11 pin 65 |
| 12 | PG13 | CN11 pin 68 |
| 13 | PG15 | CN11 pin 64 |
| 14 | PF6 | CN11 pin 9 |
| 15 | PF11 | CN12 pin 62 |

## DS1302 (morpho, 3-wire bit-bang — not I2C)
| Signal | MCU | Morpho |
|---|---|---|
| CLK | PD3 | CN11 pin 40 |
| DAT | PD4 | CN11 pin 39 |
| RST | PD7 | CN11 pin 45 |
| VCC | 3.3 V | CN11 pin 16 |
| GND | GND | CN11 pin 19 |

## Deferred buses (named for later stages)
Wire when that stage starts; pins are reserved here so stage 1 does not steal them.

| Bus | Role | MCU | Notes |
|---|---|---|---|
| I2C1 | Uno fake sensor | PB8 SCL, PB9 SDA (Arduino D15/D14) | Through level shifter |
| SPI1 | Uno SPI device | PA5 SCK, PA6 MISO, PA7 MOSI; NSS TBD | Prefer SPI1 over SPI3 (PB3 = SWO) |
| USART2 | M5StickC | PD5 TX, PD6 RX (CN9 D53/D52) | Both sides 3.3 V |
| Ethernet | Nucleo RJ45 | on-board PHY | Leave PHY pins alone; no DIY remap |

## Which stage uses what
| Stage | Pins from this map |
|---|---|
| 1. Timer + 16 LEDs | LED bank PE/PG/PF above — **GPIO done:** `leds` / `leds <mask>` / `leds sweep` (PWM and timer→BSRR DMA later) |
| 2. DS1302 | PD3 / PD4 / PD7 |
| 3. Internal RTC (LSE) | PC14 / PC15 (crystal; already reserved) |
| 4. LCD + ADC | PF12, PD15, PF14, PE11, PE9, PF13, PA3; PD14 input |
| 5–6. I2C / SPI + Uno | PB8/PB9; PA5/PA6/PA7 |
| 9. UART + M5 | PD5 / PD6 |
| 14. Ethernet | on-board RJ45 |

## References
- UM1974 Table 20 — NUCLEO-H743ZI ST Zio pin assignments
- UM1974 Table 21 — ST morpho CN11/CN12 (includes H743ZI)
- MB1137 schematic in [`docs/reference/nucleo-144/`](../reference/nucleo-144/)
