# Zephyr RTOS support for the M5Stack StickS3 (ESP32-S3) — board `m5stack_sticks3`

[![CI](https://github.com/thc1006/zephyr-m5stack-sticks3/actions/workflows/ci.yml/badge.svg)](https://github.com/thc1006/zephyr-m5stack-sticks3/actions/workflows/ci.yml)
[![License: Apache-2.0](https://img.shields.io/badge/License-Apache_2.0-blue.svg)](LICENSE)
[![Zephyr](https://img.shields.io/badge/Zephyr-697b32395-7f52ff.svg)](.github/workflows/ci.yml)
[![Board](https://img.shields.io/badge/board-m5stack__sticks3-informational.svg)](https://github.com/zephyrproject-rtos/zephyr/tree/main/boards/m5stack/m5stack_sticks3)

This repository builds a validation app for the **M5Stack StickS3 / M5StickS3
K150** (ESP32-S3-PICO-1-N8R8, 8 MB flash and 8 MB PSRAM). It uses the
[upstream board](https://github.com/zephyrproject-rtos/zephyr/pull/110205) and
adds its remaining peripherals as an extra module and app overlay.

Captured board runs cover boot/console, the two front buttons, the BMI270 IMU
and ST7789(P3) LCD. The [validation matrix](docs/05_VALIDATION_MATRIX.md)
records each run's revision and scope; these are not current-head guarantees.
CI and the bootstrap helper default to Zephyr `697b32395`.

<p align="center">
  <img src="evidence/PXL_20260529_235120410.jpg" width="300"
       alt="M5Stack StickS3 running this Zephyr port: ST7789P3 LCD showing a green color-fill frame, board powered over USB-C and held in hand">
  &nbsp;&nbsp;
  <img src="evidence/PXL_20260529_235122375.jpg" width="300"
       alt="M5Stack StickS3 running this Zephyr port: ST7789P3 LCD showing a white color-fill frame">
</p>
<p align="center"><sub>The M5Stack StickS3 running this Zephyr port — the ST7789P3 LCD during the
color-fill test (green and white frames), powered over USB-C. Full logs and more
photos in <a href="evidence/"><code>evidence/</code></a>.</sub></p>

Aliases people search for: *M5StickS3*, *M5Stick S3*, *StickS3 K150*,
*M5Stack StickS3 Zephyr*, *Zephyr ESP32-S3 board port*, *M5PM1 PMIC Zephyr
regulator*, *ST7789P3 Zephyr display*.

## Quick answer (TL;DR)

| Question | Answer |
| --- | --- |
| Does Zephyr support the M5Stack StickS3? | Yes, the board is upstream as `m5stack_sticks3`. |
| What do the board logs cover? | Boot/console, buttons, BMI270 IMU and LCD; see the validation matrix for later audio/IR experiments and their revisions. |
| What remains? | M5PM1 charge/status integration, Grove, RMT integration and low-power measurements. The synchronized ES8311 codec needs a new board run. |
| How is the LCD powered? | A `regulator-fixed` uses the upstream M5PM1 GPIO controller to gate the L3B rail. |

## Hardware

| Component | Part | Bus / pins | Status |
| --- | --- | --- | --- |
| SoC | ESP32-S3-PICO-1-N8R8 (8 MB flash, 8 MB PSRAM) | USB-Serial/JTAG | runtime-verified |
| Buttons | KEY1 (middle), KEY2 (right) | GPIO G11 / G12 (active-low) | runtime-verified |
| IMU | Bosch BMI270 | I²C `0x68` (G48/G47) | runtime-verified |
| Display | ST7789P3 135×240 | SPI2 (mipi-dbi-spi), CS G41, offsets x=52/y=40 | runtime-verified |
| LCD/audio/IR power | M5PM1 PMIC | I²C `0x6e`, rail via PYG2 (L3B) | runtime-verified (LCD rail) |
| Audio codec | ES8311 | I²C `0x18` + I²S | historical audio evidence; synchronized codec needs board validation |
| IR TX/RX | — | G46 TX (LEDC) / G42 RX (GPIO) | historical NEC evidence; RMT integration pending |
| Grove Port.A | external I²C, optional | SDA G9 / SCL G10, I2C1 | software integration; external-device board validation pending |

## Quick start

```bash
# 1. Repo integrity check (always runnable, no Zephyr needed).
bash verify.sh

# 2. One-time: create the pinned Zephyr workspace + SDK (review first).
bash scripts/bootstrap_zephyr_ubuntu.sh

# 3. Build the validation app for the board.
bash scripts/build_m5sticks3.sh
# or directly:
ZEPHYR_EXTRA_MODULES=$PWD west build -p always -b m5stack_sticks3/esp32s3/procpu app

# 4. Flash and watch the console (device on USB-C).
west flash
west espressif monitor
```

On Windows, flash/monitor from the host — the ESP32-S3 USB-Serial/JTAG needs
`esptool --after watchdog-reset`. See `docs/10_HARDWARE_FLASHING_NOTES.md` and
`scripts/flash_windows.ps1` / `scripts/monitor_windows.ps1`.

## Project scope

The project carries app integration, build helpers and captured board evidence.
It depends on upstream ESP32-S3 and M5PM1 support. The remaining contribution
work is listed in [the upstream plan](docs/07_UPSTREAM_PLAN.md).

The optional [Grove Port.A scanner](docs/18_GROVE_PORT_A.md) adds an external
I²C page. Build it with `bash scripts/build_grove.sh`; the default image keeps
it disabled. Issue #11 still needs an external-device run with hardware evidence.

## Evidence & honesty rule

The optional [M5PM1 power/status integration](docs/19_M5PM1_POWER_STATUS.md)
adds charging-status and source-bitmap readout plus separately gated, explicit
charge-enable shell controls. Build the status image with
`bash scripts/build_power.sh`. Board verification for issue #1 remains pending.

Attach working claims to the revision and conditions recorded in `evidence/`.
A build, emulator test or earlier board run does not establish behavior of a
new driver revision. Verification levels are defined in
[the validation matrix](docs/05_VALIDATION_MATRIX.md). New hardware claims need
build, flash and serial logs plus photo or video evidence.

## Repository map

```text
.
├── CONTRIBUTING.md                   # Project conventions, rules, Definition of Done
├── docs/                             # SDD, TDD, ADRs, prior art, validation, upstream plan
├── app/boards/                       # StickS3 peripherals the upstream board does not describe
├── drivers/mfd/                      # M5PM1 native_sim emulator (the drivers are upstream)
├── drivers/audio/                    # ES8311 module copy; emulator is test-local
├── dts/bindings/                     # Devicetree bindings for the above
├── app/                              # Minimal hardware-validation app
├── tests/                            # Host-side integrity + native_sim ztest
├── scripts/                          # Bootstrap / build / flash helpers
├── tools/                            # Repo quality checks
└── evidence/                         # Build/flash/serial logs + LCD photos
```

## Documentation

- `CONTRIBUTING.md` — conventions, verification levels, Definition of Done.
- `docs/02_SDD.md`, `docs/03_TDD.md` — software/test design.
- `docs/05_VALIDATION_MATRIX.md` — what is verified and how.
- `docs/07_UPSTREAM_PLAN.md` — plan for contributing to Zephyr.
- `docs/10_HARDWARE_FLASHING_NOTES.md` — verified flash/monitor procedure.
- `docs/20_IR_RMT.md` — optional upstream RMT profile and deferred IR acceptance.
- `docs/21_POWER_BASELINE.md` — standalone sleep builds and future current measurements.

## License

Apache-2.0 (matching Zephyr). See `LICENSE`.
