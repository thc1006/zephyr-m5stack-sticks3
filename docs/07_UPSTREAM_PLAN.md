# Upstream Contribution Plan

Status checked on 2026-11-28 against Zephyr
[`bc833f469ee6`](https://github.com/zephyrproject-rtos/zephyr/tree/bc833f469ee653b7755881b8850792a4e14bacbb).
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
count. The remaining [power task](https://github.com/thc1006/zephyr-m5stack-sticks3/issues/1)
is charge-enable and power-source/status integration. Check the selected
fields against the [vendor register map](https://github.com/m5stack/M5PM1/blob/main/src/M5PM1.h)
and capture board readback evidence. Low-power and wake behavior remain in
[issue #12](https://github.com/thc1006/zephyr-m5stack-sticks3/issues/12).

## ES8311 audio

The [codec driver](https://github.com/zephyrproject-rtos/zephyr/pull/113312)
merged on November 17. Its [test-local emulator follow-up](https://github.com/zephyrproject-rtos/zephyr/pull/126135)
is still open. Do not open another codec driver PR.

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

The current app uses LEDC for NEC transmission and GPIO edges for reception.
[Issue #9](https://github.com/thc1006/zephyr-m5stack-sticks3/issues/9) now tracks
using the existing RMT backend. Build the board overlay, verify TX/RX timing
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
