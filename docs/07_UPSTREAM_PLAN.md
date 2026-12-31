# Upstream Contribution Plan

Status checked on 2027-01-01 against Zephyr
[`6ca1ee107bf2`](https://github.com/zephyrproject-rtos/zephyr/tree/6ca1ee107bf289064886aa2d860a6130a0674969).
Keep changes small and attach validation to the revision that was tested.

## Board and display

The [StickS3 board port](https://github.com/zephyrproject-rtos/zephyr/pull/110205)
is merged. This repository uses `m5stack_sticks3/esp32s3/procpu` from upstream
and supplies its remaining peripherals through
`app/boards/m5stack_sticks3_esp32s3_procpu.overlay`. The build script sets
`ZEPHYR_EXTRA_MODULES`; there is no second board definition or `BOARD_ROOT`.

The [MIPI DBI color-coding change](https://github.com/zephyrproject-rtos/zephyr/pull/110156)
and [per-device chip-select check](https://github.com/zephyrproject-rtos/zephyr/pull/115254)
are also merged. HW-034 records the latter's historical no-regression comparison
on the ordinary single-CS display path. Its build, flash, serial and photo
evidence is indexed in `docs/05_VALIDATION_MATRIX.md`; it does not validate an
out-of-range chip-select index or the current upstream head.

The upstream board does not describe the LCD yet. A
[draft PR](https://github.com/zephyrproject-rtos/zephyr/pull/131429) adds the
panel, its backlight and the L3B supply. Until the pinned Zephyr has that change,
the overlay here keeps its own nodes. Remove them when the pin moves past it: both
sides define the labels `lcd_power` and `lcd_backlight`, which fails the build.

The [shared ST77xx driver](https://github.com/zephyrproject-rtos/zephyr/pull/130906)
merged on December 30. It replaces `CONFIG_ST7789V` with `CONFIG_ST77XX` and
inverts the colors only when the node has `display-inversion`.

Future board changes should move only a verified overlay delta upstream.
Check existing nodes and bindings before proposing another driver.

## M5PM1 power support

The [M5PM1 driver suite](https://github.com/zephyrproject-rtos/zephyr/pull/109961)
is merged. Reuse its MFD, GPIO, ADC, regulator and watchdog support. This
repository no longer vendors the earlier MFD/GPIO/ADC drivers; it retains an
M5PM1 emulator for its tests. The LCD rail uses `regulator-fixed` on
the upstream GPIO controller.

The app already estimates battery state of charge from VBAT through
`zephyr,fuel-gauge-composite`. This is voltage-based estimation, not a charge
count. An optional [charger driver](19_M5PM1_POWER_STATUS.md) covers the software
side of the [power task](https://github.com/thc1006/zephyr-m5stack-sticks3/issues/1):
charge enable, charge status and power sources. It is not upstream and still
needs board readback evidence. Low-power and wake behavior remain in
[issue #12](https://github.com/thc1006/zephyr-m5stack-sticks3/issues/12).

## ES8311 audio

The [codec driver](https://github.com/zephyrproject-rtos/zephyr/pull/113312)
merged on November 17, and its [test-local emulator follow-up](https://github.com/zephyrproject-rtos/zephyr/pull/126135)
on December 16. Do not open another codec driver PR.

The module now uses the merged driver and binding at `bc833f469ee6`, with
the test-local emulator layout from PR #126135 (`0acb9c0a6f50`). It retains
the out-of-tree Kconfig dependency and pinned-workspace test metadata. The
app explicitly starts capture and mutes its codec directions before dropping
their I2S clocks. Existing HW-016 through HW-034 records describe their
original revisions; a new board run must validate this synchronized version.

The `upstream-main` CI job grafts the module copy into a fresh upstream tree
and compiles it. It checks source compatibility, not equivalence with the
merged implementation or audio operation on hardware.

## IR and RMT

Zephyr now has an [ESP32 RMT backend for pulse_io](https://github.com/zephyrproject-rtos/zephyr/blob/bc833f469ee653b7755881b8850792a4e14bacbb/drivers/pulse_io/pulse_io_esp32_rmt.c),
including TX/RX support and an ESP32-S3 path. The [byte-transfer sample](https://github.com/zephyrproject-rtos/zephyr/tree/bc833f469ee653b7755881b8850792a4e14bacbb/samples/drivers/pulse_io/byte_transfer)
and hardware-loopback tests are starting points for StickS3 integration.

By default the app uses LEDC for NEC transmission and GPIO edges for reception.
`CONFIG_APP_IR_RMT` selects an optional transport on the RMT backend, tracked in
[issue #9](https://github.com/thc1006/zephyr-m5stack-sticks3/issues/9). Verify TX/RX timing
and NEC decoding on the board, and retain build/flash/serial/photo evidence.
There is no recorded StickS3 RMT run. Additional remote-control protocols and
a generic decoder subsystem remain separate work.

## Other board work

- [Grove Port.A](https://github.com/thc1006/zephyr-m5stack-sticks3/issues/11)
  now has an optional I2C1 scanner using the vendor's SDA9/SCL10 default;
  [configuration and limits](18_GROVE_PORT_A.md) are documented. An
  external-device board run with captured evidence remains pending.
- [Low-power modes](https://github.com/thc1006/zephyr-m5stack-sticks3/issues/12)
  need measured current reduction and verified wake behavior.
- Recheck upstream Wi-Fi support before changing the board. Keep runtime
  credentials in the appropriate sample; do not upstream the demo's stored
  SSID/PSK path. Historical Wi-Fi logs do not validate a new radio/PSRAM mix.

## Before submission

State the problem, exact revision, commands, performed validation and remaining
limits. Run the relevant Zephyr checks and `bash verify.sh`. Hardware claims
need captured build, flash and serial logs plus photo or video evidence.
Keep local execution and reviewer-reported board results distinct.
