# Bench station pin map

Nucleo-H743ZI connector → MCU pin assignments only.
Plan, checks, buy list, inventory, stages: [Roadmap — Plan](../roadmap.md#plan).
Firmware pins already used: [Board](../../src/bsp/h7/board.md).
UM1974 Tables 20–21: [`docs/reference/nucleo-144/`](../reference/nucleo-144/).

**CN11/CN12** need soldered male headers before morpho wiring. LEDs/DS1302 on morpho.

## Wiring cautions
- Uno through the level shifter; M5StickC, DS1302, IMU are 3.3 V direct.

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
| I2C1 | IMU first, then Uno | PB8 SCL, PB9 SDA (Arduino D15/D14) | IMU **3.3 V** direct; Uno via level shifter |
| SPI1 | Uno SPI device | PA5 SCK, PA6 MISO, PA7 MOSI; NSS TBD | Prefer SPI1 over SPI3 (PB3 = SWO) |
| USART2 | M5StickC | PD5 TX, PD6 RX (CN9 D53/D52) | Both sides **3.3 V** |
| Ethernet | Nucleo RJ45 | on-board PHY | Leave PHY pins alone; no DIY remap |

## Which stage uses what
Stage numbers match [Roadmap — Firmware stages](../roadmap.md#firmware-stages).

| Stage | Pins from this map |
|---|---|
| 1. LEDs | LED bank PE/PG/PF above (`leds` / mask / sweep) |
| 2. Ethernet / ARP+ICMP+HTTP | Done — RJ45; ping / `http://192.168.1.61/` ([roadmap Done](../roadmap.md#done)) |
| 3. Pi bench watcher | Done — eth `.60` / wifi `.4`; `pi-smoke` + `bench_watch` ([roadmap Done](../roadmap.md#done)) |
| 4. DS1302 | PD3 / PD4 / PD7 (plan #18) |
| 5. I2C + IMU | PB8/PB9 (plan #21–22); Uno later via shifter |
| 6. UART + M5 | PD5 / PD6 (plan #23–24); Wi‑Fi stretch #25 |
| 7. Internal RTC (LSE) | PC14 / PC15 (crystal; already reserved) |
| 8. SPI + Uno | PA5/PA6/PA7 |

## References
- UM1974 Table 20 — NUCLEO-H743ZI ST Zio pin assignments
- UM1974 Table 21 — ST morpho CN11/CN12 (includes H743ZI)
- MB1137 schematic in [`docs/reference/nucleo-144/`](../reference/nucleo-144/)
