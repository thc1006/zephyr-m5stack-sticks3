# Grove Port.A I2C scanner

Issue [#11](https://github.com/thc1006/zephyr-m5stack-sticks3/issues/11).
External-device operation is **not yet hardware-verified** for this integration.

## Wiring and configuration

The [official StickS3 pin map](https://docs.m5stack.com/en/core/StickS3) lists
the custom connector as black GND, red 5V, yellow G9 and white G10. It does not
assign fixed I2C roles. This overlay follows the external default in
[M5Unified at fb20bf98cf73](https://github.com/m5stack/M5Unified/blob/fb20bf98cf73416bf15e004cd4b2237972900f7d/src/M5Unified.inl#L98-L104):

| Signal | Pin | Controller |
| --- | --- | --- |
| SDA | GPIO9 (yellow) | I2C1 |
| SCL | GPIO10 (white) | I2C1 |
| GND | black | common ground |

I2C0 remains on GPIO47/48 for the on-board devices. I2C1 uses 100 kHz and
open-drain pins. Use a known device compatible with 3.3 V I2C logic and suitable
pull-ups; the ESP32's weak internal pull-ups do not establish that an external
bus meets its electrical requirements. Do not pull the signal lines up to 5 V.
Check the device's supply requirements separately from its I2C logic levels.
The red connector pin is labelled 5V, not 3.3V. This feature does not enable
external power or change any M5PM1/charger/boost settings; verify the available
supply for the test setup before connecting a device.

## Build and use

```bash
bash scripts/build_grove.sh
```

Or, from a configured Zephyr workspace:

```bash
ZEPHYR_EXTRA_MODULES=/path/to/zephyr-m5stack-sticks3 \
west build -p always -b m5stack_sticks3/esp32s3/procpu \
  /path/to/zephyr-m5stack-sticks3/app -- \
  -DEXTRA_CONF_FILE=overlay-grove.conf \
  -DEXTRA_DTC_OVERLAY_FILE=overlay-grove.overlay
```

Both overlays are required. `CONFIG_APP_GROVE` defaults to off; enabling it
without an enabled `grove-i2c` alias is a build error.

Use the normal buttons to enter GROVE. Each entry starts one asynchronous
scan of 0x08–0x77. The page shows the ACK count and up to eight hexadecimal
addresses. Serial logs list every ACK, the probe count and any error. Leave and
re-enter to rescan. There is no automatic background scan outside this page.

Probes send only the address with the write bit and STOP, without register
data. They still perform bus transactions, so use devices whose documented
protocol permits probing. An ACK does not identify the device or verify a
driver. `-EIO` and `-ENXIO` are treated as NACK-like results; in particular,
`-EIO` can also represent another transfer failure. Zero ACKs therefore do not
prove that no device is connected. Other controller errors stop the scan;
the page retains partial ACKs and shows the error code. No error or empty
result is a hardware-validation pass.

## Tests and remaining acceptance

`tests/app_grove` runs the production worker through Zephyr's emulated I2C
controller. It checks address-only messages, reserved-address exclusion,
sparse/full/empty results, early abort on controller errors, concurrent
request rejection and clearing of previous results. It does not model
ESP32 electrical timing, pull-ups or connector power.

HW-035 in [the test plan](03_TDD.md) remains pending. Keep issue #11 open until
a known external device's address is observed on a physical StickS3 and the
build, flash, serial and photo/video evidence is captured under `evidence/`.
