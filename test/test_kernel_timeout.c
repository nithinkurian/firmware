/*
 * Host test for the timeout arithmetic in src/os/kernel/include/kernel.h, mainly around the 32-bit
 * tick wrap (49.7 days at 1 kHz), which a normal run never reaches.
 *   gcc -Wall -Isrc/os/kernel/include -Isrc/os/include test/test_kernel_timeout.c -o /tmp/t && /tmp/t
 */

#include "kernel.h"
#include <stdio.h>

static uint32_t fake_now;
uint32_t get_rtos_tick_count() { return fake_now; }
void port_wait(const void *object, uint32_t ticks) { (void)object; fake_now += ticks; }

static int failures;
#define CHECK(cond) do { if(!(cond)) { printf("FAIL line %d: %s\n", __LINE__, #cond); failures++; } } while(0)

int main(void)
{
	kernel_timeout_t t;

	//plain case
	fake_now = 1000;
	kernel_timeout_start(&t, fake_now, 100);
	CHECK(kernel_timeout_left(&t) == 100);
	fake_now = 1099;
	CHECK(kernel_timeout_left(&t) == 1);
	fake_now = 1100;
	CHECK(kernel_timeout_left(&t) == 0);

	//deadline past the wrap: start 10 ticks before UINT32_MAX, 100 tick timeout
	fake_now = UINT32_MAX - 9;
	kernel_timeout_start(&t, fake_now, 100);
	CHECK(kernel_timeout_left(&t) == 100);
	fake_now = UINT32_MAX;
	CHECK(kernel_timeout_left(&t) == 91);
	fake_now = 0;	//wrapped
	CHECK(kernel_timeout_left(&t) == 90);
	fake_now = 89;
	CHECK(kernel_timeout_left(&t) == 1);
	fake_now = 90;
	CHECK(kernel_timeout_left(&t) == 0);
	fake_now = 5000;	//long after: stays expired, no "huge time left" after the wrap
	CHECK(kernel_timeout_left(&t) == 0);

	//forever never expires
	kernel_timeout_start(&t, fake_now, KERNEL_WAIT_FOREVER);
	fake_now += 0x80000000U;
	CHECK(kernel_timeout_left(&t) == KERNEL_WAIT_FOREVER);

	//kernel_wait: false only once the time is used up
	fake_now = UINT32_MAX - 4;
	kernel_timeout_start(&t, fake_now, 10);
	CHECK(kernel_wait(NULL, &t));	//sleeps the full 10 ticks across the wrap
	CHECK(fake_now == 5);
	CHECK(!kernel_wait(NULL, &t));

	//ms conversion
	CHECK(kernel_ms_to_ticks(0) == 0);
	CHECK(kernel_ms_to_ticks(1500) == 1500);
	CHECK(kernel_ms_to_ticks(RTOS_WAIT_FOREVER) == KERNEL_WAIT_FOREVER);

	printf(failures ? "%d failure(s)\n" : "kernel timeout tests passed\n", failures);
	return failures ? 1 : 0;
}
