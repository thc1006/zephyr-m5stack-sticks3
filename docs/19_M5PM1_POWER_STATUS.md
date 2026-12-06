# M5PM1 power and charging status

This optional integration implements the software portion of
[issue #1](https://github.com/thc1006/zephyr-m5stack-sticks3/issues/1).
Board verification is deferred until hardware is available. No charge-current
or voltage setting is programmed, and initialization preserves CHG_EN.

## Build

```bash
bash scripts/build_power.sh
```

The equivalent app arguments are:

```text
-DEXTRA_CONF_FILE=overlay-power.conf
-DEXTRA_DTC_OVERLAY_FILE=overlay-power.overlay
```

`CONFIG_APP_POWER_STATUS` defaults to off. With it enabled, POWER shows the
valid 5VIN/5VINOUT sources, VBAT-node validity, CHG_STAT and CHG_EN readback.
Each failed property read becomes `n/a`; serial telemetry uses `-1` for that
property. The three properties are sampled separately and can span a physical
transition. Source bits describe node voltages, not a selected current path.

## API and wiring

The `m5stack,m5pm1-charger` child reuses the upstream MFD and GPIO drivers.
The board maps `charge-status-gpios` to M5PM1 GPIO0, active low. GPIO2 remains
the LCD/L3B enable and GPIO3 the amplifier. Sources:
[the board pin map](https://docs.m5stack.com/en/core/StickS3),
[M5Unified's status implementation](https://github.com/m5stack/M5Unified/blob/fb20bf98cf73416bf15e004cd4b2237972900f7d/src/utility/Power_Class.inl#L4051-L4065),
and the [M5PM1 datasheet](https://m5stack-doc.oss-cn-shenzhen.aliyuncs.com/1207/M5PM1_Datasheet_EN.pdf).

| Operation | Meaning |
| --- | --- |
| `charger_get_prop(..., CHARGER_PROP_STATUS, ...)` | CHG_STAT active = charging; inactive = not charging |
| `CHARGER_PROP_ONLINE` | A valid external 5VIN or 5VINOUT source |
| `CHARGER_M5PM1_PROP_POWER_SOURCES` | `custom_uint`: PWR_SRC 0x04 bits 0/1/2 = 5VIN/5VINOUT/VBAT node |
| `CHARGER_M5PM1_PROP_CHARGE_ENABLED` | `custom_bool`: CHG_EN register bit readback |
| `charger_charge_enable(..., bool)` | Masked update of PWR_CFG 0x06 bit 0 only |

The two custom properties are defined in `include/zephyr/drivers/charger/m5pm1.h`.
All other writes and unsupported properties return `-ENOTSUP`, including
charge-current/voltage limits, health and physical battery presence. No full
or discharging state is inferred from an inactive CHG_STAT signal. The VBAT
source bit cannot establish battery presence: the datasheet notes that an
unconnected battery node can float when charging is enabled.

PWR_SRC is a bitmap, not a scalar source index. The official M5PM1 library
contains a conflicting scalar description; this implementation follows the
datasheet and [M5Unified's bitmap definition](https://github.com/m5stack/M5Unified/blob/fb20bf98cf73416bf15e004cd4b2237972900f7d/src/utility/power/M5PM1_Class.hpp#L65-L106).
Register access errors propagate to the caller. A failed write can leave the
physical setting uncertain; inspect readback before retrying.

## Explicit bench controls

For the optional shell commands, combine both configuration files:

```text
-DEXTRA_CONF_FILE=overlay-power.conf;overlay-charge-control.conf
-DEXTRA_DTC_OVERLAY_FILE=overlay-power.overlay
```

This additionally enables `CONFIG_APP_CHARGE_CONTROL`; it defaults to off.
The commands are `charge status`, `charge enable` and `charge disable`.
Only an explicitly invoked enable/disable command writes CHG_EN. Each successful
command reads the bit back; a transport or readback error is reported without
claiming a successful physical charging change. Neither status polling nor
these commands change boost, LCD/audio rails, or charging limits.

## Validation and remaining acceptance

Native tests exercise the real charger/MFD/GPIO path with an emulated register
file: all source combinations, status polarity, read failures, all initial
power-byte values for enable/disable, read/write fault propagation, unsupported
properties, and deferred-init failure. Init assertions check that CHG_EN and
the LCD/amp fields survive. The emulator validates transactions against the
documented protocol; it is not a physical charger model.

Before closing #1, record the PMIC revision and supply/battery conditions,
verify CHG_EN/status readback on the board, and capture build, flash, serial
and photo/video evidence. Register readback alone does not measure charging
current. Grove supply direction, RMT behavior and sleep-current measurements
retain their own acceptance tests.
