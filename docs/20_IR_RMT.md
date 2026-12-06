# Experimental IR with upstream pulse_io

Issue #9 has a software implementation. Optical TX/RX, timing and power routing
have not been tested on a StickS3. Keep the issue open until that evidence exists.

## Separate Zephyr profile

The default workspace remains on `697b32395` and uses the existing LEDC/GPIO IR
transport. The optional RMT build pins Zephyr
[`9803fa3e031fcd012b224bc8642635872b21db05`](https://github.com/zephyrproject-rtos/zephyr/tree/9803fa3e031fcd012b224bc8642635872b21db05),
which contains the upstream `pulse_io` ESP32 RMT driver. Use a separate workspace;
do not update the normal audio workspace for this experiment.

Prepare a virtual environment with the project's usual Zephyr prerequisites,
then, with `west` available:

```bash
mkdir -p "$HOME/zephyrproject-m5sticks3-rmt"
cd "$HOME/zephyrproject-m5sticks3-rmt"
git clone https://github.com/zephyrproject-rtos/zephyr.git zephyr
git -C zephyr checkout --detach 9803fa3e031fcd012b224bc8642635872b21db05
west init -l zephyr
west update --narrow -o=--depth=1
uv venv .venv
uv pip install --python .venv/bin/python west -r zephyr/scripts/requirements.txt
```

Return to this repository and run `bash scripts/build_ir_rmt.sh`. The helper
checks the source revision and uses that workspace's `.venv`. SDK 1.0.1 is used
in CI. Set `ZEPHYR_SDK_INSTALL_DIR` if it is outside the usual SDK search paths.

This profile loads upstream drivers directly, without `ZEPHYR_EXTRA_MODULES`.
The newer upstream ES8311 binding conflicts with the legacy module binding.
The application-specific amplifier binding is under `app/dts/bindings` so both
profiles can find it. Audio and the optional out-of-tree charger profile are
outside this RMT configuration; combining them needs a separate migration.

## Transport and failure behavior

The existing source-derived IR mappings remain G46 TX and G42 RX. The overlay
uses `RMT_OUT0_GPIO46` and `RMT_IN0_GPIO42`; on ESP32-S3 those use hardware
channels 0 and 4. LEDC is disabled in this profile to avoid sharing the TX pin.
See the [upstream pin definitions](https://github.com/zephyrproject-rtos/zephyr/blob/9803fa3e031fcd012b224bc8642635872b21db05/include/zephyr/dt-bindings/pinctrl/esp32s3-pinctrl.h)
and [board schematic](https://docs.m5stack.com/en/core/StickS3).

TX requests a 1 MHz symbol clock, 38 kHz carrier and 33% duty cycle. Marks are
high, spaces and the TX idle level are low. RX captures the demodulated,
active-low envelope with a 50 us input filter and a 12 ms idle threshold. These
are configuration requests; their physical timing still requires measurement.

A worker captures into a static 128-symbol buffer. A mutex serializes capture
and transmission; a TX request can wait for the 250 ms capture timeout. TX has
a 500 ms timeout. Errors stop the affected channel before buffer reuse. If stop
fails, the transport becomes unavailable until reset. Non-timeout capture
errors delay the next attempt by 20 ms. The receive decoder
checks levels, bounds, the NEC checksum and the final mark. Repeat frames count
only after a complete frame has been accepted.

The amplifier is held inactive because its line shares the TX signal. The app
does not change the IR supply direction, boost voltage or charge control. Check
the board's supply setup before optical tests. A successful driver transaction
and the UI counters do not prove that an IR receiver saw a valid frame.

## Verification and deferred acceptance

Native tests exercise all 256 standard NEC addresses, pulse polarity, timing,
leading/trailing idle, repeat frames, truncation, invalid durations and checksum
failures. CI builds both transports at their respective source revisions.
These checks cover encoding and compilation, not RMT interrupt timing or light.

When hardware is available, capture the build, flash and serial logs plus a
photo/video. Measure carrier, duty, mark/space timing and idle polarity; receive
a known remote, test repeat frames and malformed/overflow captures, then verify
external-device TX reception. Check both IR supply directions and amplifier
inactivity. Record every supply setting. Close #9 only after those results have
been reviewed; hardware work is currently deferred by the owner.
