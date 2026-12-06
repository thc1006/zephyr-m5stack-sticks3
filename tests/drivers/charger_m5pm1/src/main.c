/* Copyright (c) 2026 Hsiu-Chi Tsai
 * SPDX-License-Identifier: Apache-2.0
 */
#include <zephyr/drivers/charger/m5pm1.h>
#include <zephyr/drivers/emul.h>
#include <zephyr/ztest.h>

static const struct device *const charger = DEVICE_DT_GET(DT_NODELABEL(charger));
static const struct device *const fault = DEVICE_DT_GET(DT_NODELABEL(charger_fault));
static const struct emul *const emul = EMUL_DT_GET(DT_NODELABEL(m5pm1));

extern uint8_t emul_m5pm1_peek(const struct emul *target, uint8_t reg);
extern void emul_m5pm1_poke(const struct emul *target, uint8_t reg, uint8_t value);
extern void emul_m5pm1_reset_log(const struct emul *target);
extern int emul_m5pm1_last_write(const struct emul *target, uint8_t reg);
extern void emul_m5pm1_set_fail(const struct emul *target, int n);
extern void emul_m5pm1_fail_after(const struct emul *target, int transfers);

static void *setup(void)
{
	zassert_true(device_is_ready(charger));
	zassert_equal(emul_m5pm1_peek(emul, 0x06), 0xB7, "init changed charging/power");
	zassert_equal(emul_m5pm1_last_write(emul, 0x06), -1, "init wrote PWR_CFG");
	zassert_equal(emul_m5pm1_peek(emul, 0x10), BIT(2) | BIT(3),
		      "CHG_STAT must be input, leaving LCD/amp modes intact");
	zassert_equal(emul_m5pm1_peek(emul, 0x11), BIT(2), "LCD output changed");
	return NULL;
}

static void before(void *fixture)
{
	ARG_UNUSED(fixture);
	emul_m5pm1_set_fail(emul, 0);
	emul_m5pm1_fail_after(emul, -1);
	emul_m5pm1_poke(emul, 0x06, 0xB7);
	emul_m5pm1_poke(emul, 0x12, BIT(0));
	emul_m5pm1_reset_log(emul);
}

ZTEST(charger_m5pm1, test_source_bitmaps_and_online)
{
	for (uint32_t bits = 0U; bits < 8U; bits++) {
		union charger_propval value;

		emul_m5pm1_poke(emul, 0x04, 0xF8U | bits);
		zassert_ok(charger_get_prop(charger, CHARGER_M5PM1_PROP_POWER_SOURCES, &value));
		zassert_equal(value.custom_uint, bits);
		zassert_ok(charger_get_prop(charger, CHARGER_PROP_ONLINE, &value));
		zassert_equal(value.online, (bits & 3U) != 0U ?
			      CHARGER_ONLINE_FIXED : CHARGER_ONLINE_OFFLINE);
	}
}

ZTEST(charger_m5pm1, test_status_is_active_low_without_full_inference)
{
	union charger_propval value;

	emul_m5pm1_poke(emul, 0x12, 0xFE);
	zassert_ok(charger_get_prop(charger, CHARGER_PROP_STATUS, &value));
	zassert_equal(value.status, CHARGER_STATUS_CHARGING);
	emul_m5pm1_poke(emul, 0x12, 0xFF);
	zassert_ok(charger_get_prop(charger, CHARGER_PROP_STATUS, &value));
	zassert_equal(value.status, CHARGER_STATUS_NOT_CHARGING);
}

ZTEST(charger_m5pm1, test_enable_preserves_every_other_bit)
{
	for (uint32_t initial = 0U; initial <= UINT8_MAX; initial++) {
		for (uint32_t enable = 0U; enable <= 1U; enable++) {
			union charger_propval value;

			emul_m5pm1_poke(emul, 0x06, initial);
			emul_m5pm1_reset_log(emul);
			zassert_ok(charger_charge_enable(charger, enable != 0U));
			zassert_equal(emul_m5pm1_peek(emul, 0x06), (initial & 0xFEU) | enable);
			zassert_ok(charger_get_prop(charger, CHARGER_M5PM1_PROP_CHARGE_ENABLED,
					    &value));
			zassert_equal(value.custom_bool, enable != 0U);
		}
	}
	zassert_equal(emul_m5pm1_peek(emul, 0x10), BIT(2) | BIT(3));
	zassert_equal(emul_m5pm1_peek(emul, 0x11), BIT(2));
}

ZTEST(charger_m5pm1, test_read_errors_leave_output_unchanged)
{
	const charger_prop_t properties[] = {CHARGER_PROP_STATUS, CHARGER_PROP_ONLINE,
		CHARGER_M5PM1_PROP_POWER_SOURCES, CHARGER_M5PM1_PROP_CHARGE_ENABLED};

	for (size_t i = 0U; i < ARRAY_SIZE(properties); i++) {
		union charger_propval value = {.custom_uint = 0x12345678U};

		emul_m5pm1_set_fail(emul, 1);
		zassert_equal(charger_get_prop(charger, properties[i], &value), -EIO);
		zassert_equal(value.custom_uint, 0x12345678U);
	}
}

ZTEST(charger_m5pm1, test_enable_read_failure_does_not_write)
{
	emul_m5pm1_set_fail(emul, 1);
	zassert_equal(charger_charge_enable(charger, false), -EIO);
	zassert_equal(emul_m5pm1_peek(emul, 0x06), 0xB7);
	zassert_equal(emul_m5pm1_last_write(emul, 0x06), -1);
}

ZTEST(charger_m5pm1, test_enable_write_failure_propagates)
{
	emul_m5pm1_fail_after(emul, 1);
	zassert_equal(charger_charge_enable(charger, false), -EIO);
	zassert_equal(emul_m5pm1_peek(emul, 0x06), 0xB7);
}

ZTEST(charger_m5pm1, test_unsupported_properties_never_write)
{
	const charger_prop_t properties[] = {CHARGER_PROP_PRESENT, CHARGER_PROP_CHARGE_TYPE,
		CHARGER_PROP_HEALTH, CHARGER_PROP_CONSTANT_CHARGE_CURRENT_UA,
		CHARGER_PROP_CONSTANT_CHARGE_VOLTAGE_UV};
	union charger_propval value = {.custom_uint = 0U};

	for (size_t i = 0U; i < ARRAY_SIZE(properties); i++) {
		zassert_equal(charger_get_prop(charger, properties[i], &value), -ENOTSUP);
		zassert_equal(charger_set_prop(charger, properties[i], &value), -ENOTSUP);
	}
	zassert_equal(charger_set_prop(charger, CHARGER_M5PM1_PROP_CHARGE_ENABLED, &value),
		      -ENOTSUP);
	zassert_equal(emul_m5pm1_last_write(emul, 0x06), -1);
}

ZTEST(charger_m5pm1, test_init_gpio_failure_keeps_device_unready)
{
	emul_m5pm1_set_fail(emul, 1);
	zassert_equal(device_init(fault), -EIO);
	zassert_false(device_is_ready(fault));
	zassert_equal(emul_m5pm1_last_write(emul, 0x06), -1);
}

ZTEST_SUITE(charger_m5pm1, NULL, setup, before, NULL, NULL);
