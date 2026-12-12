/*
 * Host test for the driver lifecycle (src/services/driver.c): every allowed and refused state
 * change, with a fake driver that records its calls and can be told to fail.
 *
 *   gcc -Wall -Wextra -Isrc/services/include test/test_driver.c src/services/driver.c -o /tmp/t && /tmp/t
 *
 * Docs: src/services/drivers.md.
 */
#include "driver.h"
#include <stdio.h>
#include <string.h>

static int failures;

#define CHECK(cond) do { if(!(cond)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); failures++; } } while(0)

//What the fake driver was asked to do, and what it should answer
static struct
{
	int init, start, read, write, ioctl, stop, deinit;
	const void *config;
	driver_status_t fail_init, fail_start, fail_stop, fail_deinit;
} fake;

static driver_status_t fake_init(driver_t *drv, const void *config)
{
	(void)drv;
	fake.init++;
	fake.config = config;
	return fake.fail_init;
}

static driver_status_t fake_start(driver_t *drv)
{
	(void)drv;
	fake.start++;
	return fake.fail_start;
}

static driver_status_t fake_read(driver_t *drv, void *buffer, uint32_t length, uint32_t *done)
{
	(void)drv;
	fake.read++;
	memset(buffer, 'r', length);
	*done = length;
	return DRIVER_OK;
}

//Takes at most 4 bytes, like a full transmit buffer
static driver_status_t fake_write(driver_t *drv, const void *buffer, uint32_t length, uint32_t *done)
{
	(void)drv;
	(void)buffer;
	fake.write++;
	*done = (length > 4U) ? 4U : length;
	return (*done == length) ? DRIVER_OK : DRIVER_ERR_BUSY;
}

static driver_status_t fake_ioctl(driver_t *drv, uint32_t request, void *arg)
{
	(void)drv;
	fake.ioctl++;
	if(request != 1U)
	{
		return DRIVER_ERR_PARAM;
	}
	//The state the request saw: stop must already have left RUNNING
	*(driver_state_t *)arg = drv->state;
	return DRIVER_OK;
}

static driver_state_t state_seen_by_stop;

static driver_status_t fake_stop(driver_t *drv)
{
	fake.stop++;
	state_seen_by_stop = drv->state;
	return fake.fail_stop;
}

static driver_status_t fake_deinit(driver_t *drv)
{
	(void)drv;
	fake.deinit++;
	return fake.fail_deinit;
}

static const driver_ops_t fake_ops =
{
	.init = fake_init, .start = fake_start, .read = fake_read, .write = fake_write,
	.ioctl = fake_ioctl, .stop = fake_stop, .deinit = fake_deinit,
};

static const driver_ops_t empty_ops = { 0 };

static void reset(driver_t *drv)
{
	memset(&fake, 0, sizeof(fake));
	drv->state = DRIVER_UNINIT;
}

static void test_normal_lifecycle(void)
{
	DRIVER_DEFINE(drv, "fake", &fake_ops);
	reset(&drv);
	int config = 42;
	uint8_t buffer[8];
	uint32_t done = 99;
	driver_state_t seen;

	CHECK(drv.state == DRIVER_UNINIT);
	CHECK(driver_init(&drv, &config) == DRIVER_OK);
	CHECK(fake.config == &config);
	CHECK(drv.state == DRIVER_READY);
	CHECK(!driver_is_running(&drv));

	CHECK(driver_ioctl(&drv, 1, &seen) == DRIVER_OK && seen == DRIVER_READY);

	CHECK(driver_start(&drv) == DRIVER_OK);
	CHECK(drv.state == DRIVER_RUNNING);
	CHECK(driver_is_running(&drv));

	CHECK(driver_write(&drv, "abc", 3, &done) == DRIVER_OK && done == 3);
	CHECK(driver_write(&drv, "abcdefg", 7, &done) == DRIVER_ERR_BUSY && done == 4);
	CHECK(driver_write(&drv, "abc", 3, NULL) == DRIVER_OK);
	CHECK(driver_read(&drv, buffer, sizeof(buffer), &done) == DRIVER_OK && done == sizeof(buffer) && buffer[0] == 'r');
	CHECK(driver_ioctl(&drv, 1, &seen) == DRIVER_OK && seen == DRIVER_RUNNING);
	CHECK(driver_ioctl(&drv, 2, NULL) == DRIVER_ERR_PARAM);

	CHECK(driver_stop(&drv) == DRIVER_OK);
	CHECK(state_seen_by_stop == DRIVER_READY);
	CHECK(drv.state == DRIVER_READY);
	CHECK(driver_start(&drv) == DRIVER_OK);	//can start again after stop
	CHECK(driver_stop(&drv) == DRIVER_OK);

	CHECK(driver_deinit(&drv) == DRIVER_OK);
	CHECK(drv.state == DRIVER_UNINIT);
	CHECK(driver_init(&drv, NULL) == DRIVER_OK);	//and init again after deinit
	CHECK(fake.config == NULL);
	CHECK(fake.init == 2 && fake.start == 2 && fake.stop == 2 && fake.deinit == 1);
}

static void test_refused_in_wrong_state(void)
{
	DRIVER_DEFINE(drv, "fake", &fake_ops);
	reset(&drv);
	uint8_t buffer[4];
	uint32_t done = 99;

	//UNINIT: only init
	CHECK(driver_start(&drv) == DRIVER_ERR_STATE);
	CHECK(driver_write(&drv, "a", 1, &done) == DRIVER_ERR_STATE && done == 0);
	CHECK(driver_read(&drv, buffer, 1, &done) == DRIVER_ERR_STATE && done == 0);
	CHECK(driver_ioctl(&drv, 1, NULL) == DRIVER_ERR_STATE);
	CHECK(driver_stop(&drv) == DRIVER_ERR_STATE);
	CHECK(driver_deinit(&drv) == DRIVER_ERR_STATE);

	//READY: no read, write, stop or second init
	CHECK(driver_init(&drv, NULL) == DRIVER_OK);
	CHECK(driver_init(&drv, NULL) == DRIVER_ERR_STATE);
	CHECK(driver_write(&drv, "a", 1, &done) == DRIVER_ERR_STATE);
	CHECK(driver_read(&drv, buffer, 1, &done) == DRIVER_ERR_STATE);
	CHECK(driver_stop(&drv) == DRIVER_ERR_STATE);

	//RUNNING: no second start or init
	CHECK(driver_start(&drv) == DRIVER_OK);
	CHECK(driver_start(&drv) == DRIVER_ERR_STATE);
	CHECK(driver_init(&drv, NULL) == DRIVER_ERR_STATE);

	//None of the refused calls reached the driver
	CHECK(fake.init == 1 && fake.start == 1 && fake.read == 0 && fake.write == 0);
	CHECK(fake.ioctl == 0 && fake.stop == 0 && fake.deinit == 0);
}

static void test_failures_go_to_error(void)
{
	DRIVER_DEFINE(drv, "fake", &fake_ops);

	reset(&drv);
	fake.fail_init = DRIVER_ERR_PARAM;
	CHECK(driver_init(&drv, NULL) == DRIVER_ERR_PARAM);
	CHECK(drv.state == DRIVER_ERROR);
	CHECK(driver_start(&drv) == DRIVER_ERR_STATE);
	CHECK(driver_ioctl(&drv, 1, NULL) == DRIVER_ERR_STATE);
	CHECK(driver_init(&drv, NULL) == DRIVER_ERR_STATE);	//deinit first
	CHECK(driver_deinit(&drv) == DRIVER_OK && drv.state == DRIVER_UNINIT);
	fake.fail_init = DRIVER_OK;
	CHECK(driver_init(&drv, NULL) == DRIVER_OK && drv.state == DRIVER_READY);

	reset(&drv);
	fake.fail_start = DRIVER_ERR_HW;
	CHECK(driver_init(&drv, NULL) == DRIVER_OK);
	CHECK(driver_start(&drv) == DRIVER_ERR_HW && drv.state == DRIVER_ERROR);

	reset(&drv);
	fake.fail_stop = DRIVER_ERR_TIMEOUT;
	CHECK(driver_init(&drv, NULL) == DRIVER_OK && driver_start(&drv) == DRIVER_OK);
	CHECK(driver_stop(&drv) == DRIVER_ERR_TIMEOUT && drv.state == DRIVER_ERROR);

	//deinit from RUNNING stops first; a failed stop is reported, but deinit still ends in UNINIT
	reset(&drv);
	CHECK(driver_init(&drv, NULL) == DRIVER_OK && driver_start(&drv) == DRIVER_OK);
	CHECK(driver_deinit(&drv) == DRIVER_OK);
	CHECK(fake.stop == 1 && fake.deinit == 1 && drv.state == DRIVER_UNINIT);

	reset(&drv);
	fake.fail_stop = DRIVER_ERR_TIMEOUT;
	fake.fail_deinit = DRIVER_ERR_HW;
	CHECK(driver_init(&drv, NULL) == DRIVER_OK && driver_start(&drv) == DRIVER_OK);
	CHECK(driver_deinit(&drv) == DRIVER_ERR_TIMEOUT);	//the first error is the one returned
	CHECK(fake.deinit == 1 && drv.state == DRIVER_UNINIT);
}

static void test_bad_arguments_and_missing_ops(void)
{
	DRIVER_DEFINE(drv, "fake", &fake_ops);
	DRIVER_DEFINE(no_ops, "none", NULL);
	DRIVER_DEFINE(empty, "empty", &empty_ops);
	reset(&drv);
	uint32_t done = 99;

	CHECK(driver_init(NULL, NULL) == DRIVER_ERR_PARAM);
	CHECK(driver_init(&no_ops, NULL) == DRIVER_ERR_PARAM);
	CHECK(driver_write(NULL, "a", 1, &done) == DRIVER_ERR_PARAM && done == 0);
	CHECK(!driver_is_running(NULL));

	CHECK(driver_init(&drv, NULL) == DRIVER_OK && driver_start(&drv) == DRIVER_OK);
	CHECK(driver_write(&drv, NULL, 1, &done) == DRIVER_ERR_PARAM);
	CHECK(driver_write(&drv, NULL, 0, &done) == DRIVER_OK && done == 0);	//empty write is fine
	CHECK(fake.write == 1);

	//No operations at all: lifecycle steps only change the state, data calls are unsupported
	CHECK(driver_init(&empty, NULL) == DRIVER_OK && empty.state == DRIVER_READY);
	CHECK(driver_start(&empty) == DRIVER_OK && empty.state == DRIVER_RUNNING);
	CHECK(driver_write(&empty, "a", 1, &done) == DRIVER_ERR_UNSUPPORTED && done == 0);
	CHECK(driver_read(&empty, &done, 1, &done) == DRIVER_ERR_UNSUPPORTED);
	CHECK(driver_ioctl(&empty, 1, NULL) == DRIVER_ERR_UNSUPPORTED);
	CHECK(driver_stop(&empty) == DRIVER_OK && empty.state == DRIVER_READY);
	CHECK(driver_deinit(&empty) == DRIVER_OK && empty.state == DRIVER_UNINIT);
}

//Each instance counts its own writes in drv->ctx
static driver_status_t counting_write(driver_t *drv, const void *buffer, uint32_t length, uint32_t *done)
{
	(void)buffer;
	(*(uint32_t *)drv->ctx) += length;
	*done = length;
	return DRIVER_OK;
}

static const driver_ops_t counting_ops = { .write = counting_write };

//Two instances of one driver: the same ops, separate data through ctx
static void test_instances_share_ops(void)
{
	uint32_t count_a = 0;
	uint32_t count_b = 0;
	DRIVER_DEFINE_CTX(a, "a", &counting_ops, &count_a);
	DRIVER_DEFINE_CTX(b, "b", &counting_ops, &count_b);
	DRIVER_DEFINE(plain, "plain", &counting_ops);
	CHECK(plain.ctx == NULL);

	CHECK(driver_init(&a, NULL) == DRIVER_OK && driver_start(&a) == DRIVER_OK);
	CHECK(driver_init(&b, NULL) == DRIVER_OK && driver_start(&b) == DRIVER_OK);
	CHECK(driver_write(&a, "abc", 3, NULL) == DRIVER_OK);
	CHECK(driver_write(&b, "x", 1, NULL) == DRIVER_OK);
	CHECK(count_a == 3 && count_b == 1);
	CHECK(driver_stop(&a) == DRIVER_OK && b.state == DRIVER_RUNNING);	//one instance's state doesn't touch the other
}

static void test_names(void)
{
	CHECK(strcmp(driver_state_name(DRIVER_RUNNING), "RUNNING") == 0);
	CHECK(strcmp(driver_state_name((driver_state_t)99), "?") == 0);
	CHECK(strcmp(driver_status_name(DRIVER_ERR_STATE), "ERR_STATE") == 0);
	CHECK(strcmp(driver_status_name((driver_status_t)99), "?") == 0);
}

int main(void)
{
	test_normal_lifecycle();
	test_refused_in_wrong_state();
	test_failures_go_to_error();
	test_bad_arguments_and_missing_ops();
	test_instances_share_ops();
	test_names();
	if(failures)
	{
		printf("%d check(s) failed\n", failures);
		return 1;
	}
	printf("driver lifecycle: all checks passed\n");
	return 0;
}
