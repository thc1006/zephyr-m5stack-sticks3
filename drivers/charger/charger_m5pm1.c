/* Copyright (c) 2026 Hsiu-Chi Tsai
 * SPDX-License-Identifier: Apache-2.0
 */
#define DT_DRV_COMPAT m5stack_m5pm1_charger

#include <zephyr/drivers/charger/m5pm1.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/mfd/m5pm1.h>

#define M5PM1_REG_PWR_SRC 0x04U
#define M5PM1_REG_PWR_CFG 0x06U
#define M5PM1_CHG_EN      BIT(0)
#define M5PM1_SOURCE_MASK GENMASK(2, 0)
#define M5PM1_EXTERNAL    (M5PM1_POWER_SOURCE_5VIN | M5PM1_POWER_SOURCE_5VINOUT)

struct charger_m5pm1_config {
	const struct device *mfd;
	struct gpio_dt_spec status;
};

static int charger_m5pm1_get_prop(const struct device *dev, charger_prop_t prop,
				union charger_propval *val)
{
	const struct charger_m5pm1_config *cfg = dev->config;
	uint8_t value;
	int ret;

	switch (prop) {
	case CHARGER_PROP_ONLINE:
	case CHARGER_M5PM1_PROP_POWER_SOURCES:
		ret = mfd_m5pm1_read_reg(cfg->mfd, M5PM1_REG_PWR_SRC, &value);
		if (ret != 0) {
			return ret;
		}
		value &= M5PM1_SOURCE_MASK;
		if (prop == CHARGER_PROP_ONLINE) {
			val->online = (value & M5PM1_EXTERNAL) != 0U ?
				      CHARGER_ONLINE_FIXED : CHARGER_ONLINE_OFFLINE;
		} else {
			val->custom_uint = value;
		}
		return 0;
	case CHARGER_PROP_STATUS:
		ret = gpio_pin_get_dt(&cfg->status);
		if (ret < 0) {
			return ret;
		}
		val->status = ret != 0 ? CHARGER_STATUS_CHARGING : CHARGER_STATUS_NOT_CHARGING;
		return 0;
	case CHARGER_M5PM1_PROP_CHARGE_ENABLED:
		ret = mfd_m5pm1_read_reg(cfg->mfd, M5PM1_REG_PWR_CFG, &value);
		if (ret != 0) {
			return ret;
		}
		val->custom_bool = (value & M5PM1_CHG_EN) != 0U;
		return 0;
	default:
		return -ENOTSUP;
	}
}

static int charger_m5pm1_set_prop(const struct device *dev, charger_prop_t prop,
				const union charger_propval *val)
{
	ARG_UNUSED(dev);
	ARG_UNUSED(prop);
	ARG_UNUSED(val);
	return -ENOTSUP;
}

static int charger_m5pm1_enable(const struct device *dev, bool enable)
{
	const struct charger_m5pm1_config *cfg = dev->config;

	return mfd_m5pm1_update_reg(cfg->mfd, M5PM1_REG_PWR_CFG, M5PM1_CHG_EN,
				  enable ? M5PM1_CHG_EN : 0U);
}

static int charger_m5pm1_init(const struct device *dev)
{
	const struct charger_m5pm1_config *cfg = dev->config;

	if (!device_is_ready(cfg->mfd) || !gpio_is_ready_dt(&cfg->status)) {
		return -ENODEV;
	}
	return gpio_pin_configure_dt(&cfg->status, GPIO_INPUT);
}

static DEVICE_API(charger, charger_m5pm1_api) = {
	.get_property = charger_m5pm1_get_prop,
	.set_property = charger_m5pm1_set_prop,
	.charge_enable = charger_m5pm1_enable,
};

#define M5PM1_CHARGER_DEFINE(inst)                                                               \
	static const struct charger_m5pm1_config charger_m5pm1_cfg_##inst = {                     \
		.mfd = DEVICE_DT_GET(DT_INST_PARENT(inst)),                                       \
		.status = GPIO_DT_SPEC_INST_GET(inst, charge_status_gpios),                       \
	};                                                                                      \
	DEVICE_DT_INST_DEFINE(inst, charger_m5pm1_init, NULL, NULL, &charger_m5pm1_cfg_##inst, \
			      POST_KERNEL, CONFIG_CHARGER_INIT_PRIORITY, &charger_m5pm1_api);

DT_INST_FOREACH_STATUS_OKAY(M5PM1_CHARGER_DEFINE)
