/*
 * Bench station 16-LED bank (GPIO). Indices 4..19 in led.c's board_pins table
 * (after YELLOW/BLUE/RED and BUTTON). Pin map: docs/guides/bench_station.md
 */

#include "bench_leds.h"
#include "drv/hal_gpio.h"
#include "hal_cpu.h"

#define BENCH_LED_BASE	4U	/* first index after BUTTON in led.c */
#define SWEEP_MS		80U

static uint16_t current_mask;

void bench_leds_set_mask(uint16_t mask)
{
	uint32_t bit;

	current_mask = mask;
	for(bit = 0U; bit < BENCH_LED_COUNT; bit++)
	{
		uint8_t index = (uint8_t)(BENCH_LED_BASE + bit);
		if((mask & (1U << bit)) != 0U)
		{
			hal_gpio_set(index);
		}
		else
		{
			hal_gpio_clear(index);
		}
	}
}

void bench_leds_clear(void)
{
	bench_leds_set_mask(0U);
}

uint16_t bench_leds_get_mask(void)
{
	return current_mask;
}

void bench_leds_sweep(void)
{
	uint32_t bit;

	for(bit = 0U; bit < BENCH_LED_COUNT; bit++)
	{
		bench_leds_set_mask((uint16_t)(1U << bit));
		busy_delay_ms(SWEEP_MS);
	}
	bench_leds_clear();
}
