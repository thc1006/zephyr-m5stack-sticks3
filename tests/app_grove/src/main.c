/* Copyright (c) 2026 Hsiu-Chi Tsai
 * SPDX-License-Identifier: Apache-2.0
 */
#include <errno.h>
#include <string.h>
#include <zephyr/drivers/emul.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/drivers/i2c_emul.h>
#include <zephyr/ztest.h>

#include "grove.h"

static int replies[128];
static uint8_t visited[GROVE_MAX_ADDRESSES];
static size_t visits;
static bool pause_transfer;
static struct i2c_emul targets[GROVE_MAX_ADDRESSES];
static const struct device target_device = {.name = "grove-test-target"};
static const struct emul target = {.dev = &target_device};
K_SEM_DEFINE(reached, 0, 1);
K_SEM_DEFINE(release, 0, 1);

static int transfer(const struct emul *emul, struct i2c_msg *msgs,
		    int num_msgs, int addr)
{
	ARG_UNUSED(emul);
	zassert_true(addr >= 0x08 && addr <= 0x77, "reserved address 0x%x", addr);
	zassert_equal(num_msgs, 1);
	zassert_equal(msgs[0].len, 0, "probe must not write register data");
	zassert_equal(msgs[0].flags & (I2C_MSG_READ | I2C_MSG_ADDR_10_BITS), 0);
	zassert_true(msgs[0].flags & I2C_MSG_STOP);
	zassert_true(visits < ARRAY_SIZE(visited), "duplicate or excessive probes");
	visited[visits++] = addr;
	if (pause_transfer) {
		pause_transfer = false;
		k_sem_give(&reached);
		zassert_ok(k_sem_take(&release, K_SECONDS(2)), "test did not release probe");
	}
	return replies[addr];
}

static const struct i2c_emul_api api = {.transfer = transfer};

static void *setup(void)
{
	const struct device *bus = DEVICE_DT_GET(DT_ALIAS(grove_i2c));

	zassert_true(device_is_ready(bus));
	for (size_t i = 0; i < ARRAY_SIZE(targets); i++) {
		targets[i].addr = 0x08 + i;
		targets[i].api = &api;
		targets[i].target = &target;
		zassert_ok(i2c_emul_register(bus, &targets[i]));
	}
	return NULL;
}

static void before(void *fixture)
{
	ARG_UNUSED(fixture);
	for (size_t i = 0; i < ARRAY_SIZE(replies); i++) {
		replies[i] = -EIO;
	}
	visits = 0;
	pause_transfer = false;
	k_sem_reset(&reached);
	k_sem_reset(&release);
}

static struct grove_result wait_done(void)
{
	struct grove_result result;
	int64_t deadline = k_uptime_get() + 2000;

	do {
		grove_snapshot(&result);
		if (!result.scanning) {
			return result;
		}
		k_msleep(1);
	} while (k_uptime_get() < deadline);
	zassert_unreachable("scan failed to complete");
	return result;
}

ZTEST(grove, test_sparse_acks_and_address_only_range)
{
	replies[0x08] = 0;
	replies[0x38] = 0;
	replies[0x77] = 0;
	replies[0x50] = -ENXIO;
	zassert_ok(grove_scan_start());
	struct grove_result result = wait_done();

	zassert_ok(result.error);
	zassert_equal(result.count, 3);
	zassert_equal(result.addresses[0], 0x08);
	zassert_equal(result.addresses[1], 0x38);
	zassert_equal(result.addresses[2], 0x77);
	zassert_equal(result.probed, 112);
	zassert_equal(visits, 112);
	for (size_t i = 0; i < visits; i++) {
		zassert_equal(visited[i], i + 0x08);
	}
}

ZTEST(grove, test_all_addresses_fit)
{
	memset(replies, 0, sizeof(replies));
	zassert_ok(grove_scan_start());
	struct grove_result result = wait_done();

	zassert_ok(result.error);
	zassert_equal(result.count, 112);
	for (size_t i = 0; i < result.count; i++) {
		zassert_equal(result.addresses[i], i + 0x08);
	}
}

ZTEST(grove, test_no_acks_is_not_a_controller_error)
{
	zassert_ok(grove_scan_start());
	struct grove_result result = wait_done();

	zassert_ok(result.error);
	zassert_equal(result.count, 0);
	zassert_equal(result.probed, 112);
}

ZTEST(grove, test_controller_errors_preserve_partial_results)
{
	const int errors[] = {-ETIMEDOUT, -EBUSY, -ENOTSUP};

	for (size_t i = 0; i < ARRAY_SIZE(errors); i++) {
		visits = 0;
		replies[0x08] = 0;
		replies[0x09] = errors[i];
		zassert_ok(grove_scan_start());
		struct grove_result result = wait_done();

		zassert_equal(result.error, errors[i]);
		zassert_equal(result.count, 1);
		zassert_equal(result.addresses[0], 0x08);
		zassert_equal(result.probed, 2);
		zassert_equal(visits, 2, "must stop after the failing address");
	}
}

ZTEST(grove, test_busy_request_and_snapshot_while_probe_is_blocked)
{
	pause_transfer = true;
	zassert_ok(grove_scan_start());
	zassert_ok(k_sem_take(&reached, K_SECONDS(1)));
	zassert_equal(grove_scan_start(), -EBUSY);
	struct grove_result result;

	grove_snapshot(&result);
	zassert_true(result.scanning);
	zassert_equal(result.count, 0);
	k_sem_give(&release);
	result = wait_done();
	zassert_ok(result.error);
	zassert_equal(result.probed, 112);
}

ZTEST(grove, test_new_request_clears_previous_addresses_and_errors)
{
	replies[0x08] = 0;
	replies[0x09] = -ETIMEDOUT;
	zassert_ok(grove_scan_start());
	struct grove_result result = wait_done();

	zassert_equal(result.count, 1);
	zassert_equal(result.error, -ETIMEDOUT);
	visits = 0;
	replies[0x08] = -EIO;
	replies[0x09] = -EIO;
	pause_transfer = true;
	zassert_ok(grove_scan_start());
	zassert_ok(k_sem_take(&reached, K_SECONDS(1)));
	grove_snapshot(&result);
	zassert_true(result.scanning);
	zassert_equal(result.count, 0);
	zassert_ok(result.error);
	zassert_equal(result.addresses[0], 0);
	k_sem_give(&release);
	result = wait_done();
	zassert_ok(result.error);
	zassert_equal(result.count, 0);
}

ZTEST_SUITE(grove, NULL, setup, before, NULL, NULL);
