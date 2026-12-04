/* Copyright (c) 2026 Hsiu-Chi Tsai
 * SPDX-License-Identifier: Apache-2.0
 */
#include "grove.h"

#include <errno.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

LOG_MODULE_REGISTER(grove, LOG_LEVEL_INF);

BUILD_ASSERT(DT_NODE_HAS_STATUS(DT_ALIAS(grove_i2c), okay),
	     "APP_GROVE needs an enabled grove-i2c alias (overlay-grove.overlay)");

static const struct device *const bus = DEVICE_DT_GET(DT_ALIAS(grove_i2c));
static struct grove_result latest;
K_MUTEX_DEFINE(result_lock);
K_SEM_DEFINE(scan_request, 0, 1);

int grove_scan_start(void)
{
	int ret = 0;

	k_mutex_lock(&result_lock, K_FOREVER);
	if (latest.scanning) {
		ret = -EBUSY;
	} else if (!device_is_ready(bus)) {
		latest = (struct grove_result){.error = -ENODEV};
		LOG_ERR("External I2C controller is not ready");
		ret = -ENODEV;
	} else {
		latest = (struct grove_result){.scanning = true};
		k_sem_give(&scan_request);
	}
	k_mutex_unlock(&result_lock);
	return ret;
}

void grove_snapshot(struct grove_result *result)
{
	k_mutex_lock(&result_lock, K_FOREVER);
	*result = latest;
	k_mutex_unlock(&result_lock);
}

static void scan_thread(void *p1, void *p2, void *p3)
{
	ARG_UNUSED(p1);
	ARG_UNUSED(p2);
	ARG_UNUSED(p3);

	while (true) {
		struct grove_result result = {0};
		uint8_t unused = 0;

		k_sem_take(&scan_request, K_FOREVER);
		for (uint8_t addr = 0x08; addr <= 0x77; addr++) {
			/* Zero payload: address + write bit + STOP, without a register write. */
			int ret = i2c_write(bus, &unused, 0, addr);

			result.probed++;
			if (ret == 0) {
				result.addresses[result.count++] = addr;
				LOG_INF("ACK at 0x%02x", addr);
			} else if (ret != -EIO && ret != -ENXIO) {
				result.error = ret;
				LOG_WRN("Scan stopped at 0x%02x: %d", addr, ret);
				break;
			}
		}
		LOG_INF("Scan: %u ACK(s), %u probed, error %d", result.count,
			result.probed, result.error);
		k_mutex_lock(&result_lock, K_FOREVER);
		latest = result;
		k_mutex_unlock(&result_lock);
	}
}

/* I2C timeouts must not hold up the UI or the system workqueue. */
K_THREAD_DEFINE(grove_worker, 1536, scan_thread, NULL, NULL, NULL, 7, 0, 0);
