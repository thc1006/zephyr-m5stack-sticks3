/* Copyright (c) 2026 Hsiu-Chi Tsai
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef M5STICKS3_CHARGER_M5PM1_H
#define M5STICKS3_CHARGER_M5PM1_H

#include <zephyr/drivers/charger.h>
#include <zephyr/sys/util.h>

/** M5PM1 charger properties, read through charger_get_prop(). */
enum charger_m5pm1_property {
	/** Raw PWR_SRC bits, returned in custom_uint; not physical battery presence. */
	CHARGER_M5PM1_PROP_POWER_SOURCES = CHARGER_PROP_CUSTOM_BEGIN,
	/** CHG_EN register readback in custom_bool; not a charge-current measurement. */
	CHARGER_M5PM1_PROP_CHARGE_ENABLED,
};

#define M5PM1_POWER_SOURCE_5VIN   BIT(0)
#define M5PM1_POWER_SOURCE_5VINOUT BIT(1)
#define M5PM1_POWER_SOURCE_VBAT   BIT(2)

#endif /* M5STICKS3_CHARGER_M5PM1_H */
