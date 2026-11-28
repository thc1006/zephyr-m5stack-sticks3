# ES8311 module checklist

The module's driver and binding match Zephyr
[`bc833f469ee6`](https://github.com/zephyrproject-rtos/zephyr/tree/bc833f469ee653b7755881b8850792a4e14bacbb).
Its tests use the test-local emulator layout from
[PR #126135](https://github.com/zephyrproject-rtos/zephyr/pull/126135),
revision `0acb9c0a6f50`. The [codec driver PR](https://github.com/zephyrproject-rtos/zephyr/pull/113312)
is merged; another codec submission is not needed.

## Source and module compatibility

The driver, binding, emulator and 100-case test body are copied unchanged.
`scripts/sync_es8311_upstream.py` emits the upstream Kconfig by removing only
the module's explicit `AUDIO_CODEC` dependency. The pinned workspace uses
`testcase.yaml` where current upstream uses `tests.yaml`.

The emulator is compiled by its test application, not the production audio
library. It has no production Kconfig option. `bash verify.sh` checks source
format, declared case count and emission; it does not execute the codec.

## Host and build validation

On Zephyr `697b32395`, twister native_sim **100/100** cases pass in each
32-bit and 64-bit GCC/Clang configuration. The shuffled-repeat scenario runs
each case six times per boot. The 64-bit suite also passes with address and
undefined-behavior sanitizers. These are register-emulator tests: they do not
model analog settling, I2S data, clocks or power sequencing.

The app now starts its codec directions after starting I2S, and stops those
directions before dropping the clocks. Capture sessions explicitly start RX;
the TX transport used for their shared clock does not unmute the DAC. A
session mutex keeps the UI helpers and capture worker from taking each
other's streams. Start errors take the same bounded stop/DROP path. An I2C
failure can still prevent confirming mute and is reported as an error.

`tests/app_audio_stream` links the actual app helper and codec emulator with
a fault-injected I2S backend. It covers ordering, capture activation,
direction isolation and start/stop failures. It does not validate the ESP32
transport on hardware. The rate-sweep clock measurement and I2S stress modes
keep the codec muted while exercising the transport.

## Hardware evidence

The earlier HW-016 through HW-034 records retain their original experimental
scope and firmware revisions. They do not validate this synchronization or
the app lifecycle changes. A new board result needs its exact revision,
build/flash/serial logs and photo or video evidence.

The app owns supplies, I2S clocks and amplifier sequencing. Validate analog
settling, power transitions, playback and microphone capture on the board.
Current integration tasks are tracked in [the upstream plan](../07_UPSTREAM_PLAN.md).
