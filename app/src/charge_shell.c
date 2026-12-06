/* Copyright (c) 2026 Hsiu-Chi Tsai
 * SPDX-License-Identifier: Apache-2.0
 */
#include <zephyr/drivers/charger/m5pm1.h>
#include <zephyr/shell/shell.h>

static const struct device *const charger = DEVICE_DT_GET(DT_NODELABEL(m5pm1_charger));

static int charge_status(const struct shell *sh, size_t argc, char **argv)
{
	union charger_propval sources;
	union charger_propval status;
	union charger_propval enabled;
	int ret;

	ARG_UNUSED(argc);
	ARG_UNUSED(argv);
	if (!device_is_ready(charger)) {
		shell_error(sh, "Charger device is not ready");
		return -ENODEV;
	}
	ret = charger_get_prop(charger, CHARGER_M5PM1_PROP_POWER_SOURCES, &sources);
	if (ret == 0) {
		ret = charger_get_prop(charger, CHARGER_PROP_STATUS, &status);
	}
	if (ret == 0) {
		ret = charger_get_prop(charger, CHARGER_M5PM1_PROP_CHARGE_ENABLED, &enabled);
	}
	if (ret != 0) {
		shell_error(sh, "Status read failed: %d", ret);
		return ret;
	}
	shell_print(sh, "PWR_SRC=0x%02x CHG_STAT=%s CHG_EN=%u", sources.custom_uint,
		    status.status == CHARGER_STATUS_CHARGING ? "active" : "inactive",
		    enabled.custom_bool ? 1U : 0U);
	return 0;
}

static int set_charge_enable(const struct shell *sh, bool enable)
{
	union charger_propval value;
	int ret;

	if (!device_is_ready(charger)) {
		shell_error(sh, "Charger device is not ready");
		return -ENODEV;
	}
	ret = charger_charge_enable(charger, enable);
	if (ret != 0) {
		shell_error(sh, "CHG_EN update failed: %d; read back before retrying", ret);
		return ret;
	}
	ret = charger_get_prop(charger, CHARGER_M5PM1_PROP_CHARGE_ENABLED, &value);
	if (ret != 0) {
		shell_error(sh, "Write completed; CHG_EN readback failed: %d", ret);
		return ret;
	}
	if (value.custom_bool != enable) {
		shell_error(sh, "CHG_EN readback differs from the requested bit");
		return -EIO;
	}
	shell_print(sh, "CHG_EN readback=%u", value.custom_bool ? 1U : 0U);
	return 0;
}

static int charge_enable(const struct shell *sh, size_t argc, char **argv)
{
	ARG_UNUSED(argc);
	ARG_UNUSED(argv);
	return set_charge_enable(sh, true);
}

static int charge_disable(const struct shell *sh, size_t argc, char **argv)
{
	ARG_UNUSED(argc);
	ARG_UNUSED(argv);
	return set_charge_enable(sh, false);
}

SHELL_STATIC_SUBCMD_SET_CREATE(charge_commands,
	SHELL_CMD(status, NULL, "Read source bitmap, CHG_STAT and CHG_EN", charge_status),
	SHELL_CMD(enable, NULL, "Set CHG_EN; preserve other power bits", charge_enable),
	SHELL_CMD(disable, NULL, "Clear CHG_EN; preserve other power bits", charge_disable),
	SHELL_SUBCMD_SET_END);
SHELL_CMD_REGISTER(charge, &charge_commands, "M5PM1 charge control and readback", NULL);
