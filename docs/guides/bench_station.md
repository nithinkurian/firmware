# Bench station pin map

Nucleo-H743ZI connector → MCU pin assignments only (no LAN how-to, no plan text).

| Doc | Role |
|-----|------|
| [Roadmap — Plan](../roadmap.md#plan) | What to do next |
| [Bench LAN](bench_lan.md) | IPs, ETH smoke, Pi SSH / watcher |
| [Board](../../src/bsp/h7/board.md) | Pins the firmware already owns |
| [`docs/reference/nucleo-144/`](../reference/nucleo-144/) | UM1974 Tables 20–21 |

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
| PC14, PC15 | LSE crystal (firmware stage: internal RTC) |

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

## SPI1 — Pi master → Nucleo slave (Zio CN7, plan #1–2)
Use ST Zio **CN7** (Arduino‑compatible sockets already on the board). **No morpho solder. No solder‑bridge change. ETH stays alone.** Do **not** plug an Arduino Uno in for this stage.

Both sides **3.3 V only**. Common GND required. Do **not** connect Pi 5 V to the Nucleo.

### Dupont map (preferred — leave ETH alone)

| Signal | Pi 4B (40‑pin) | Nucleo CN7 | CN7 pin | MCU pin | Notes |
|--------|----------------|------------|---------|---------|--------|
| SCLK | **pin 23** (GPIO11) | **D13** | 10 | **PA5** | SPI1_SCK |
| MISO | **pin 21** (GPIO9) | **D12** | 12 | **PA6** | SPI1_MISO (Nucleo → Pi) |
| MOSI | **pin 19** (GPIO10) | **D22** | 13 | **PB5** | SPI1_MOSI — **not D11** |
| CE / NSS | **pin 24** (GPIO8 / CE0) | **D10** | 16 | **PD14** | GPIO chip‑select |
| GND | **pin 25** (or any GND) | **GND** | 5 or 17 | GND | mandatory |

**Leave D11 unconnected.** D11 defaults to PA7, which is Ethernet CRS_DV — touching it breaks LAN.

Firmware: SPI1 slave with MOSI on **PB5**, SCK **PA5**, MISO **PA6**, NSS **PD14**.

Pi enable (once): `dtparam=spi=on` in `/boot/firmware/config.txt` (or `/boot/config.txt`), reboot → `/dev/spidev0.0`.

### Why not D11?
D11 = PA7 = RMII CRS_DV (JP6 ON). Alternatives we are **not** using: change SB121/SB122, or break ETH. **D22 (PB5)** is already on CN7 and is SPI1_MOSI — use that.

### Other cautions
- Prefer **SPI1** over SPI3 — PB3 is SWO (**D23** — do not use for SPI).
- Optional: logic analyzer on D13 / D12 / D22 / D10.
- Arduino Uno on this bus later needs a **level shifter** (5 V) — not for this stage.

## Deferred buses (named for later stages)
Wire when that stage starts; pins are reserved here so LED bring-up does not steal them.

| Bus | Role | MCU | Notes |
|---|---|---|---|
| I2C1 | IMU first, then Uno | PB8 SCL, PB9 SDA (Arduino **D15/D14**, CN8) | IMU **3.3 V** direct; Uno via level shifter |
| SPI1 | Pi master → Nucleo slave | see [SPI1 section](#spi1--pi-master--nucleo-slave-zio-cn7-plan-12) | CN7: D13/D12/**D22**/D10 (skip D11) |
| USART2 | M5StickC | PD5 TX, PD6 RX (CN9 D53/D52) | Both sides **3.3 V** |
| Ethernet | Nucleo RJ45 | on-board PHY | Leave PHY + D11 alone; how-to → [Bench LAN](bench_lan.md) |

## Which stage uses what
Stage numbers match [Roadmap — Firmware stages](../roadmap.md#firmware-stages).

| Stage | Pins / notes |
|---|---|
| 1. LEDs | LED bank PE/PG/PF (`leds` / mask / sweep) |
| 2. Ethernet | RJ45 only — [Bench LAN](bench_lan.md) |
| 3. Pi LAN watcher | same LAN — [Bench LAN](bench_lan.md) |
| 4. Pi bench host | ST‑LINK USB → Pi (USART3 VCP) — Done |
| 5. STM32 user USB | Second micro‑USB (MCU OTG FS) → Pi; CDC — Done |
| 6. SPI Pi → Nucleo | CN7 D13/D12/D22/D10 ← Pi SPI0; see [SPI1](#spi1--pi-master--nucleo-slave-zio-cn7-plan-12) |
| 7. DS1302 | PD3 / PD4 / PD7 (plan #15) |
| 8. I2C + IMU | PB8/PB9 (plan #16–17); Uno later via shifter |
| 9. UART + M5 | PD5 / PD6 USART2 (plan #18–19); Wi‑Fi #20 |
| 10. Internal RTC (LSE) | PC14 / PC15 |

## References
- UM1974 Table 20 — NUCLEO-H743ZI ST Zio pin assignments
- UM1974 Table 21 — ST morpho CN11/CN12 (includes H743ZI)
- MB1137 schematic in [`docs/reference/nucleo-144/`](../reference/nucleo-144/)
