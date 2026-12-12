#ifndef BENCH_LEDS_H
#define BENCH_LEDS_H

/*
 * External 16-LED bank on Nucleo morpho (bench station stage 1, GPIO only).
 * Pins live in the same hal_gpio table as the Nucleo user LEDs (led.c); call after led_init().
 *
 * Docs: docs/guides/bench_station.md
 */

#include <stdint.h>

#define BENCH_LED_COUNT	16U

/* Bit 0 = LSB = morpho PE1 … bit 15 = PF11. All off when mask is 0. */
void bench_leds_set_mask(uint16_t mask);
void bench_leds_clear(void);
uint16_t bench_leds_get_mask(void);
/* Light one LED at a time (LSB→MSB), ~80 ms each; busy-waits. */
void bench_leds_sweep(void);

#endif /* BENCH_LEDS_H */
