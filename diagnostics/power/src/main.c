/* Copyright (c) 2026 Hsiu-Chi Tsai
 * SPDX-License-Identifier: Apache-2.0
 */
#include <inttypes.h>

#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/mfd/m5pm1.h>
#include <zephyr/kernel.h>
#include <zephyr/pm/device.h>
#include <zephyr/pm/pm.h>
#include <zephyr/pm/policy.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/poweroff.h>

#include <esp_sleep.h>

static const struct device *const pmic = DEVICE_DT_GET(DT_NODELABEL(diag_pmic));

static int snapshot_pmic(void)
{
	const uint8_t registers[] = {0x02, 0x03, 0x06, 0x09, 0x11};
	uint8_t values[ARRAY_SIZE(registers)];

	if (!device_is_ready(pmic)) {
		return -ENODEV;
	}
	for (size_t i = 0; i < ARRAY_SIZE(registers); i++) {
		int ret = mfd_m5pm1_read_reg(pmic, registers[i], &values[i]);

		if (ret != 0) {
			printk("PMIC read reg=0x%02x failed: %d\n", registers[i], ret);
			return ret;
		}
	}
	printk("PMIC hw=%02x fw=%02x pwr_cfg=%02x i2c_cfg=%02x gpio_out=%02x\n",
	       values[0], values[1], values[2], values[3], values[4]);
	/* PMIC idle shutdown can cut the SoC rail. Do not confuse it with CPU sleep. */
	return (values[3] & 0x0fU) == 0U ? 0 : -EIO;
}

#if defined(CONFIG_PM_DIAG_LIGHT)
static atomic_t pm_entries;
static atomic_t pm_exits;

static void state_entry(enum pm_state state)
{
	if (state == PM_STATE_STANDBY) {
		atomic_inc(&pm_entries);
	}
}

static void state_exit(enum pm_state state)
{
	if (state == PM_STATE_STANDBY) {
		atomic_inc(&pm_exits);
	}
}

static struct pm_notifier notifier = {.state_entry = state_entry, .state_exit = state_exit};

static int prepare_light_sleep(void)
{
	const struct device *const timer = DEVICE_DT_GET(DT_NODELABEL(rtc_timer));

	if (!device_is_ready(timer)) {
		return -ENODEV;
	}
	if (!pm_device_wakeup_is_capable(timer) || !pm_device_wakeup_enable(timer, true)) {
		return -ENOTSUP;
	}
	pm_notifier_register(&notifier);
	return 0;
}
#endif

#if defined(CONFIG_PM_DIAG_DEEP)
static const struct gpio_dt_spec keys[] = {
	GPIO_DT_SPEC_GET(DT_ALIAS(sw0), gpios),
	GPIO_DT_SPEC_GET(DT_ALIAS(sw1), gpios),
};

BUILD_ASSERT(DT_GPIO_PIN(DT_ALIAS(sw0), gpios) == 11 &&
	     DT_GPIO_PIN(DT_ALIAS(sw1), gpios) == 12, "Review wake pin mask for this board");

static int prepare_deep_sleep(void)
{
	for (size_t i = 0; i < ARRAY_SIZE(keys); i++) {
		int ret;

		if (!gpio_is_ready_dt(&keys[i])) {
			return -ENODEV;
		}
		ret = gpio_pin_configure_dt(&keys[i], GPIO_INPUT);
		if (ret != 0) {
			return ret;
		}
		ret = gpio_pin_get_dt(&keys[i]);
		if (ret != 0) {
			printk("Wake key G%u is held or unreadable: %d\n", keys[i].pin, ret);
			return ret < 0 ? ret : -EBUSY;
		}
	}
	/* The GPIO driver can log an EXT1 error without returning it. Check directly. */
	esp_err_t err = esp_sleep_enable_ext1_wakeup_io(BIT64(11) | BIT64(12),
						     ESP_EXT1_WAKEUP_ANY_LOW);

	if (err != ESP_OK) {
		printk("EXT1 arm failed: %d\n", err);
		return -EIO;
	}
	err = esp_sleep_enable_timer_wakeup((uint64_t)CONFIG_PM_DIAG_INTERVAL_MS * 1000U);
	if (err != ESP_OK) {
		printk("Timer arm failed: %d\n", err);
		return -EIO;
	}
	return 0;
}
#endif

int main(void)
{
	int ret;

#if defined(CONFIG_PM_DIAG_LIGHT)
	pm_policy_state_lock_get(PM_STATE_STANDBY, PM_ALL_SUBSTATES);
#endif
	printk("Wake causes=0x%08" PRIx32 "\n", esp_sleep_get_wakeup_causes());
#if defined(CONFIG_PM_DIAG_DEEP)
	printk("EXT1 wake pins=0x%016" PRIx64 "\n", esp_sleep_get_ext1_wakeup_status());
#endif
	ret = snapshot_pmic();
	if (ret != 0) {
		printk("PMIC precondition failed: %d; diagnostic stopped\n", ret);
		return ret;
	}
#if defined(CONFIG_PM_DIAG_DEEP)
	/* Leave a boot/reflash observation window before configuring wake sources. */
	k_msleep(1000);
	ret = prepare_deep_sleep();
	if (ret != 0) {
		printk("Deep sleep preparation failed: %d; diagnostic stopped\n", ret);
		return ret;
	}
	printk("Deep sleep requested; timer=%d ms, G11/G12 active low\n",
	       CONFIG_PM_DIAG_INTERVAL_MS);
	k_busy_wait(10000);
	sys_poweroff();
#else
#if defined(CONFIG_PM_DIAG_LIGHT)
	ret = prepare_light_sleep();
	if (ret != 0) {
		printk("Light sleep preparation failed: %d; diagnostic stopped\n", ret);
		return ret;
	}
	pm_policy_state_lock_put(PM_STATE_STANDBY, PM_ALL_SUBSTATES);
#endif
	while (true) {
		int64_t before;

		printk("profile=%s interval_ms=%d\n",
		       IS_ENABLED(CONFIG_PM_DIAG_LIGHT) ? "light" : "idle",
		       CONFIG_PM_DIAG_INTERVAL_MS);
		/* Same console-drain delay for the baseline and light profiles. */
		k_busy_wait(10000);
		before = k_uptime_get();
		k_msleep(CONFIG_PM_DIAG_INTERVAL_MS);
		printk("elapsed_ms=%lld wake_causes=0x%08" PRIx32 "\n",
		       (long long)(k_uptime_get() - before), esp_sleep_get_wakeup_causes());
#if defined(CONFIG_PM_DIAG_LIGHT)
		printk("standby_entries=%ld standby_exits=%ld (policy notifications)\n",
		       (long)atomic_get(&pm_entries), (long)atomic_get(&pm_exits));
#endif
	}
#endif
	return 0;
}
