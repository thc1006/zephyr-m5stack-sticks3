# Test-Driven Development Plan

## Graphics blitter

`tests/app_gfx` runs `gfx.c` and `font.c` on native_sim with a display that keeps what
is written to it. It is built with `-ftrivial-auto-var-init=pattern`, so a descriptor
field that is left unset is not zero by chance.

After an unblank error, drawing must stay off until `gfx_init()` succeeds. `-ENOSYS`
must not turn it off.

A clipped glyph must have the same pixels as that part of a whole glyph, and no padding.

The LCD test on the board is still needed.

## M5PM1 charger and power status (2026-12-07, issue #1)

Test the real charger/MFD/GPIO chain on native_sim with the M5PM1 emulator.
Cover all eight source bitmaps, masking of reserved bits, active-low CHG_STAT,
read failures without fabricated values, CHG_EN readback, and unsupported
properties. Exercise enable/disable over every initial register byte and
preserve all other power bits. Inject faults before the masked read and at
the write; errors must propagate. Check init preserves CHG_EN and leaves the
LCD and amplifier GPIO fields intact. Test a deferred charger initialization
failure and expose only ready devices to app/shell consumers.

Build default, status-only and explicit shell-control firmware against pinned
Zephyr `697b32395414`; include the enabled path in CI. Run GCC/Clang native
tests and `bash verify.sh`. These results establish software behavior only.
Compile the SoC readout with the non-deprecated percentage API in all three
firmware profiles.

Hardware acceptance remains deferred because no development board is available:
record the PMIC revision, known supply/battery conditions, charge-enable/status
readback, and build/flash/serial/photo evidence before closing #1. Register
readback alone does not establish a physical change in charge current. Grove,
RMT timing and low-power/wake measurements retain their separate board tests.

## Optional IR RMT backend (2026-12-07, issue #9)

Unit-test the production pulse converter with native_sim: NEC round trips,
active-high TX versus active-low RX, optional leading/trailing idle, repeats,
missing stop marks, truncation, invalid levels, zero/oversized durations,
bad checksums and insufficient output capacity. Rejected input must not
overwrite the caller's last frame. Build both the legacy IR profile at the
ordinary pin and RMT at the recorded pulse_io-capable pin.
Confirm that both profiles discover the app-specific amplifier binding and
that the RMT profile does not load the duplicate legacy ES8311 binding.

Inspect channel cleanup, capture/transmit serialization and the non-timeout
error retry delay; immediate errors must not spin continuously. Compile the
enabled backend in CI. Keep its workspace revision separate from the default
firmware pin. Run verify.sh and the native suite with GCC and Clang.

Hardware tests are deferred until a board is available: establish IR supply
and amplifier state, measure carrier/envelope timing, receive a known NEC
remote, and compare decoding and timeout behavior with captured evidence.
Neither pure pulse vectors nor a successful firmware build passes issue #9's
optical/timing acceptance criteria.

## Standalone power baseline (2026-12-07, issue #12)

Build idle, RTC-timer light sleep and timer/button deep sleep for StickS3.
Inspect generated PM/config flags and G11/G12 wake polarity, compile the quiet
variant, and run verify.sh. Include these diagnostic builds in CI. Code review
must check M5PM1 read errors, held-button rejection, EXT1/timer-arm errors and that
no charge/boost/rail write is introduced by the application.
Check that light-sleep preparation errors retain the standby policy lock.

With hardware available later, record firmware hashes, PMIC revision/settings,
reset/wake causes and repeated wake cycles. Compare baseline/light/deep current
using an external instrument under recorded supply, USB/debug, peripheral and
logging conditions. PM notifications and elapsed k_sleep time alone do not
prove physical sleep or energy savings. Do not close #12 until its measured
current reduction and working wake have captured evidence.

## Grove Port.A integration (2026-12-04, issue #11)

Before implementing the scanner, define native_sim coverage of the actual
worker and Zephyr I2C API with an emulated bus: visit every address from 0x08
through 0x77 once, send no payload, skip reserved addresses, collect sparse
ACKs and all 112 ACKs without truncation, and distinguish an empty result from
a scan aborted by a controller error. Check `-EIO` and `-ENXIO` NACK handling.
Pause a transfer to verify that a second request returns `-EBUSY` while a
snapshot stays available; after completion, retry and check stale results are
cleared. Test timeout, busy-bus and unsupported-operation failures.

Run these tests on 32-bit and 64-bit native_sim; build the default and Grove
StickS3 configurations against CI's pinned Zephyr revision. Inspect generated
devicetree for the separate I2C1 controller, SDA9/SCL10 and 100 kHz. Add the
Grove configuration to the firmware CI matrix and run `bash verify.sh`.

Download the firmware and Twister artifacts from the new CI run. Check that
the Grove firmware `.config` contains `CONFIG_APP_GROVE=y` and
`CONFIG_I2C_ESP32=y`, alongside its linker map. Confirm that Twister's generated
`.config` files are retained too. A successful upload without these hidden
files does not satisfy configuration-evidence retention.

HW-035 (pending): use a known compatible external I2C device with documented
power and pull-ups. Record its expected address, supply and wiring; enter the
GROVE page and capture matching serial/LCD results. Repeat with the device
disconnected and confirm navigation remains responsive. Save build, flash,
serial and photo/video evidence under `evidence/`. Host tests cannot pass this
hardware acceptance test or close issue #11.

## Upstream publication gate regression tests (2026-11-28)

Before changing the scripts, reproduce the false-clean paths with the
current versions: a deleted comment author, malformed comment JSON, more
than 100 comments, paginated review arrays with an approval on page two,
and a failed fork-ref lookup. Test probe errors with the dismissal override
enabled, and a PR head that changes while its reviews are read.

The corrected scripts must fail these cases without printing a clean
result. Positive controls cover an empty thread, another person's latest
comment, no approvals, and a genuinely new branch. An approval must block
by default; only that explicit result can be overridden. Check Bash syntax
and run the fixture suite from `bash verify.sh` without network or containers.
Run the message checks with ripgrep unavailable, including missing-sign-off
and generated-footer rejection, to cover the CI runner's tool set.

## Upstream tracking maintenance (2026-11-28)

Check PR states and source links against the recorded upstream revision.
Confirm that this repository has no board copy or board-root module setting,
and that its build script uses ZEPHYR_EXTRA_MODULES. Verify the RMT backend
and ESP32-S3 sample paths. Review the HW-034 build/flash/serial/photo record
with its ordinary single-CS scope. Run verify.sh and check documentation
links without treating the result as a firmware or hardware test.

## ES8311 module synchronization (2026-11-28)

Compare emitted driver, Kconfig, binding and test sources with the recorded
upstream revisions. Run all 100 cases and shuffled repeats on 32-bit and
64-bit native_sim with GCC and Clang against pinned Zephyr `697b32395`; run
64-bit address/undefined-behavior sanitizers. Confirm the emulator is linked
only into its test app, and compile the production codec with emulation
enabled but without the test backend. Build the StickS3 default, audio,
audio-rate-sweep and I2S-stress configurations. Run verify.sh and the existing
scoped compliance checks. Record these as host/build results; retain the
original limits of historical board runs. Exercise the actual app stream
helper with the real emulated codec: show that the legacy output-only call
leaves RX muted, then check RX start/stop ordering, direction isolation and
rollback on I2S/codec start errors. Trace all app cleanup paths, including
the rate sweep, for codec stop before transport DROP or DRAIN.
`tests/app_audio_diagnostics` builds `audio.c` on the host with fake APIs. It makes the
sweep's cleanup calls fail and checks their order and the returned error. It needs a C
compiler. Without one it is skipped with a message, or fails when `CI` is set.
It also fails each canary allocation in turn. The stress test must then fail and still
return every block.
A TX or RX count that is one too low or too high at the end must fail it too.

## Build-helper and feature-status corrections (2026-12-04)

Run the Wi-Fi and demo helpers with a temporary workspace and a recording
`west` command. Check their board target, extra-module path and overlay
arguments, and verify that neither helper sets `BOARD_ROOT`. Exercise both
the default and overridden board arguments without real Wi-Fi credentials.

Inspect IR's active source for LEDC TX and GPIO-edge RX, retain the PSRAM/Wi-Fi
guard expression, and check its wording against the existing Kconfig policy.
Build the default firmware and run `bash verify.sh`. These checks establish
helper arguments and compilation, not radio coexistence or IR hardware behavior.

## Testing philosophy

Embedded board-port TDD is not only unit testing. It combines:

1. Host-side structure tests.
2. Build-only tests through Zephyr/Twister.
3. Hardware-in-the-loop/manual evidence tests.
4. Regression logs for each board milestone.

## Test pyramid

```text
Hardware evidence tests       few, high value, manual/HIL
Twister build tests           medium quantity, automated when Zephyr exists
Host structure tests          many, fast, always runnable
Markdown/source checks        always runnable
```

## Always-runnable host tests

Run:

```bash
bash verify.sh
```

Covers:

- required files exist.
- forbidden AI co-author footers absent.
- source pin table file exists.
- shell scripts pass `bash -n`.
- markdown files have no obvious unresolved placeholders except intentional TODO markers.

`verify.sh` also runs the host tests. They build an app source file with fake Zephyr
APIs and need a C compiler. Without one they are skipped with a message, or fail when
`CI` is set.

- `python3 tests/host/run.py heartbeat` runs the main loop and checks the printed
  accelerations.
- `python3 tests/host/run.py ir` feeds edges to the GPIO callback: a repeat before any
  frame, an invalid frame, a counter that wraps, and a frame cut off by a transmission.
  Its `concurrent` case decodes frames in one thread and reads them in two others.
  The timing of a real interrupt needs a board.
- `python3 tests/host/run.py ble` checks the bytes that are read and advertised, partial
  reads, and updates during a read. The controller and the radio need a board.

## Zephyr build tests

Run after bootstrapping Zephyr:

```bash
bash scripts/build_m5sticks3.sh
```

Target acceptance:

- Board target is discoverable.
- Validation app compiles.
- Build artifacts generated under `build/`.

## Driver unit tests (emulator, no hardware)

The custom drivers are unit-tested with I2C emulators on `native_sim`, so the
driver logic is covered without hardware (CI-friendly).

### M5PM1 MFD path (the on-board power path)

`tests/drivers/m5pm1_mfd` exercises the path the board actually uses: the
`m5stack,m5pm1` MFD parent (`mfd_m5pm1.c`) + its GPIO child (`gpio_m5pm1.c`) +
ADC child (`adc_m5pm1.c`) + a top-level `regulator-fixed` (the L3B/LCD rail)
switched through MFD GPIO2. (It replaces the earlier interim
`m5stack,m5pm1-l3b-regulator` ztest, deleted once this MFD path was
hardware-verified — HW-010.)

```bash
west build -p always -b native_sim -d build_test \
  tests/drivers/m5pm1_mfd -- -DZEPHYR_EXTRA_MODULES=$PWD
./build_test/zephyr/zephyr.exe
```

Result 2026-06-01: 4/4 pass. The devices init at boot in the on-board
POST_KERNEL order (I2C 50 < MFD 80 < adc 81 < gpio 82 < regulator-fixed 83); the
emulator seeds every driver-touched register to the OPPOSITE of its expected
post-init value and drops the first I2C transfer, so each assertion is
load-bearing. The 4 tests:

- **idle-sleep disable** — `mfd_m5pm1_init()` must write reg 0x09 = 0x00 (the
  local delta vs PR #109961); the seed is 0xFF, so a no-op fails.
- **wake-retry** — the emulator fails the first I2C transfer; the MFD must still
  come ready because init retries the ID read (remove the retry → not-ready).
- **PYG2 enable** — enabling the `regulator-fixed` drives PYG2 high via the full
  plain-GPIO push-pull sequence (FUNC0 cleared, MODE output, DRV push-pull, OUT
  high), auto-enabled by `regulator-boot-on`.
- **VBAT read** — `adc_read()` on logical channel 1 returns the seeded VBAT
  millivolts (a wrong register/byte-order/channel yields a different value).

A fifth test writes one register once and another 130 times, and reads back the last
value of both.

### ES8311 codec

`tests/drivers/audio/es8311` exercises the in-repo ES8311 codec driver against
the Zephyr audio codec API with an I2C emulator:

```bash
west build -p always -b native_sim -d build_test \
  tests/drivers/audio/es8311 -- -DZEPHYR_EXTRA_MODULES=$PWD
./build_test/zephyr/zephyr.exe
```

Result 2026-06-02: 11/11 pass. Grown to 72/72 across the 2026-07 adversarial reviews. Covers chip-ID read (a foreign chip id
is rejected with `-ENODEV` and the device is left not-ready), the 16 kHz / 16-bit
playback configure sequence + write ordering, the capture (ADC) configure sequence,
**the route transitions** (a route programs BOTH directions and powers the one it
does not carry DOWN - the earlier test asserted that a capture-only route left the
DAC *untouched*, which was not a test of correct behaviour but a pin holding the bug
in place: this driver deliberately never resets the codec, so a DAC a previous route
powered up stayed up), **a dirty register file** (the early tests all started from
an all-zero emulator, which is a chip in exactly the state the driver would like to
find it in, so the suite structurally could not see the one defect class the no-reset
design creates; four tests now seed a dirty chip first, and three of them fail on the
driver as it stood before HW-023), **a failed `configure()` disarming start but never stop** (the
I2C failure is walked across every transfer, not just the first; `start_output()`
must not unmute, and `stop_output()` MUST still attempt the mute -- the first version
gated the mute on the route too, which was a fail-open: a configure() that died on
its first write changes nothing on the chip, so the old route's DAC was left powered,
unmuted and driving the amplifier while the off switch had been disconnected. The
test that asserted "writes nothing" was pinning that bug, not testing behaviour),
**the quiesce ordering** (the mutes and the DAC power-down must precede the first
write to the clock manager: gating the clock of a live DAC freezes its modulator on
the last sample, which is a DC step into the amplifier), every supported sample rate emitting an identical clock-register set, the
rejected rates / word sizes / non-zero `mclk_freq`, volume/mute set,
unsupported-route/format/property rejection, `apply_properties()` holding its lock
across its writes, and I2C-error propagation. The route-power and chip-id cases are
**mutation-tested**: back either fix out of the driver and exactly the matching case
goes red. The ADC register values are reference-derived and pin the driver contract;
they are silicon-validated at HW-016, and the route-transition values at HW-019
(PASS, 2026-07-12: all seven route registers read back off the real part).

Honesty limits: each emulator is a dumb byte-store, NOT an independent oracle —
it cannot catch a register *meaning* error shared by driver+emulator (mitigated
by the on-hardware bring-up, which is independent: HW-003/010 for the LCD rail,
HW-006 for audio). So these are **logic-verified, not silicon-verified** — pair
with the hardware tests below.

### IR NEC encode/decode

`tests/drivers/ir_nec` unit-tests the protocol logic on `native_sim`, with no
hardware and no emulator (pure functions):

```bash
west build -p always -b native_sim -d build_test \
  tests/drivers/ir_nec -- -DZEPHYR_EXTRA_MODULES=$PWD
./build_test/zephyr/zephyr.exe
```

Covers `nec_encode()` (LSB-first addr/~addr/cmd/~cmd framing) and `nec_decode()`
fed synthetic mark/space duration vectors: an ideal frame, a jittered-but-in-
tolerance frame, a frame with a bad leader, one with a bad address/command
checksum, and a repeat frame. Decode must accept the valid ones and reject the
invalid ones. These are logic tests; the separate LEDC/GPIO-edge hardware
record is HW-005. They do not validate the rejected MCPWM capture path.

### Wi-Fi station logic

`tests/drivers/wifi` unit-tests the pure station logic on `native_sim`, with no
hardware and no driver (the esp32 wifi driver does not build on native_sim):

```bash
west build -p always -b native_sim -d build_test \
  tests/drivers/wifi -- -DZEPHYR_EXTRA_MODULES=$PWD
./build_test/zephyr/zephyr.exe
```

52 cases over six suites: `wifi_cfg` (SSID 1..32, PSK 8..63 / SAE 8..128, open
ignores key, unknown security rejected), `wifi_sec` (needs-psk + labels),
`wifi_rssi` (bar thresholds at -55/-65/-75/-85 dBm), `wifi_scan` (dedupe by BSSID
keeping strongest + RSSI-descending sort), `wifi_fsm` (connect counting,
exponential backoff doubling + cap + overflow guard, give-up, reset, disconnect),
and `wifi_ap` (SSID clamp/terminate, short-MAC zero-fill). Logic-verified; the
`net_mgmt`/`wifi_mgmt` glue and the IPv4 capture are validated on hardware
(HW-014/HW-015).

### Battery SoC logic

`tests/drivers/battery` unit-tests the pure battery helpers in `app/src/battery.c`
on `native_sim` (no hardware, no driver): `bat_soc_bars` (map 0-100% to a 0..N
bar, clamped), `bat_power_source` (VIN mV above/below the present threshold, with
a guard band), and the display formatting. The SoC% itself comes from the
upstream `zephyr,fuel-gauge-composite` OCV lookup (not re-implemented here); these
tests cover only the app-side mapping/formatting. Logic-verified.

```sh
west build -p always -b native_sim -d build_test \
  tests/drivers/battery -- -DZEPHYR_EXTRA_MODULES=$PWD
./build_test/zephyr/zephyr.exe
```

## Hardware tests

### HW-001 boot + console

Steps:

1. Put StickS3 in download mode.
2. Flash validation app.
3. Open serial monitor.
4. Capture boot banner.

Pass criteria:

- Serial console prints `M5StickS3 Zephyr validation app`.
- No reset loop for 60 seconds.

### HW-002 buttons

Pass criteria:

- KEY1 and KEY2 press events are visible in serial log or display state.

Note (2026-05-30): verified at the GPIO level (G11/G12 read low on press,
`evidence/20260530-buttons.log`) AND via the gpio-keys interrupt/input-event
path — pressing KEY2 produced `BUTTON code=2 PRESSED`/`released`
(`evidence/20260530-b34.log`). The earlier zero-event captures were mistimed
presses, not a broken path.

### HW-003 LCD

Depends on the M5PM1 PMIC rail (L3B / PYG2) being enabled first. As of P3 the
rail is a top-level `regulator-fixed` (`lcd_power`) driven by the M5PM1 MFD gpio
child (`<&m5pm1_gpio 2>`), replacing the interim `m5stack,m5pm1-l3b-regulator`
node. Without the rail the panel is unpowered (dark).

Init-priority contract: the L3B `regulator-fixed` enables via the gpio child, so
it must init after GPIO_M5PM1 (82) and before the display (85). `prj.conf` sets
`CONFIG_REGULATOR_FIXED_INIT_PRIORITY=83` → order I2C(50) < MFD(80) <
ADC_M5PM1(81) < GPIO_M5PM1(82) < regulator-fixed(83) < display(85). The default
75 would init the rail before the gpio child (enable-gpio write fails → dark
panel); confirmed via `.config` and the linker priority `SORT`.

Pass criteria:

- LCD displays controlled content (color fill or status page).

Result (2026-05-30): PASS (interim L3B regulator). Panel cycles R/G/B/W fills;
serial `disp=ready`. Evidence: `evidence/20260530-lcd.log`.

Result (2026-06-01): PASS via the P3 MFD path. After the M5PM1 MFD restructure
(L3B as `regulator-fixed` on the gpio child) the LCD powers and shows the demo
dashboard - user-confirmed on hardware (read the POWER page). The init-priority
chain + the MFD idle-sleep/wake-retry handling work as designed. Boot/run log
`evidence/20260601-hw010-p3-battery-boot.log`.

### HW-004 BMI270

Pass criteria:

- Accel/gyro readings change when board is moved.

### HW-005 IR (NEC TX + RX)

IR uses the LEDC carrier on G46 for TX and GPIO edge interrupts on G42 for RX,
with NEC encode/decode in `app/src/nec.c` (unit-tested, see "IR NEC encode/decode").
Gated `CONFIG_APP_IR`.

Pass criteria:

- TX: a transmitted NEC frame is observable - the IR LED flashes (visible through
  a phone camera) and/or a receiver decodes the known address/command.
- RX: pointing a known NEC remote at G42 decodes a stable, correct address and
  command on the serial log.
- Loopback (headline self-test): a frame transmitted on G46 is captured and
  decoded on G42 of the same device, matching what was sent.
- Speaker-amp interaction documented: the AW8737 amp is OFF during receive (it is
  off at rest; the rule is "do not beep while capturing").

Result (2026-06-01): TX and RX both PASS (runtime-verified). IR runs on stock
drivers (Zephyr 4.4 has no ESP32 RMT driver): TX via the LEDC ~38 kHz carrier on
G46; RX via a GPIO edge interrupt on G42 (the MCPWM capture path was tried first
but drops edges during the fast 67 ms NEC burst). NEC encode/decode in
`app/src/nec.c` (native_sim ztest 9/9).

- TX: emits NEC on hardware (serial `ir_tx addr=0x04 cmd=0x1b (#n)`, also
  phone-camera-visible); LCD stays lit.
- RX hardware: a real remote produced ~10k edges in 40 s on the G42 line (HOME
  page, TX silent), so the receiver works and receives external IR of any
  protocol.
- NEC decode: an on-device TX->RX loopback decodes the transmitted NEC frame
  (`IR RX addr=0x04 cmd=0x1b`); the GPIO RX measures a real 9 ms + 4.5 ms leader.
- The tested remote is not NEC, so it is not decoded to addr/cmd, but it still
  registers on the "IR act" edge counter. Decoding other protocols is out of
  scope (Zephyr has no IR subsystem for protocol decoders); NEC is the supported
  reference protocol.
- Ambient/loopback notes: only a real 9 ms + 4.5 ms leader starts a frame, so
  mains-light flicker is rejected (idle is clean); RX is suspended during a TX
  burst.

Gated `CONFIG_APP_IR`. Evidence: `evidence/20260601-ir-hw-session.md` +
`evidence/20260601-ir-rx-edges.log` (real-remote edge activity).

### HW-006 audio

Pass criteria:

- ES8311 register access succeeds.
- I2S playback or loopback works at one sample rate.

Result (2026-06-01): PASS. The in-repo ES8311 codec driver (Zephyr audio codec
API, native_sim ztest 72/72) configures the codec at 16 kHz / 16-bit
(MCLK-from-BCLK) and a 440 Hz beep plays from the speaker on entering the AUDIO
page - user-confirmed. The AW8737 amp is enabled via the M5PM1 MFD gpio child
(masked write), and the LCD stayed lit when the amp toggled (L3B rail preserved).
The amp is off except during playback. Boot/run log
`evidence/20260601-hw006-p5-audio-boot.log`.

### HW-007 demo skeleton (modular app)

Verifies the P0 modularization introduced no regression and the page model works.

Pass criteria:

- Serial still prints the boot banner + periodic heartbeat (uptime/IMU/buttons).
- The LCD shows a stable frame (no crash or reset loop).
- Pressing KEY1/KEY2 changes the active page index, visible in the serial log.

Result (2026-05-31): PASS. Modular app boots clean (display ready 135x240,
healthy heartbeat, BMI270 gravity tracks Z); instant button navigation
user-confirmed on hardware (KEY1 next / KEY2 prev cycling HOME/IMU/DIAG,
semaphore-woken so presses respond immediately). Boot/run log
`evidence/20260531-hw007-p0-boot.log`. Button input-event log: see HW-002.

### HW-008 text rendering

Verifies the P1 RGB565 font blitter renders legible text on the ST7789V.

Pass criteria:

- PAGE_HOME shows readable, upright text (title + a live uptime line) on the LCD,
  with no garbling, mirroring, or rotation.
- The uptime value increments over time.

Result (2026-05-31): PASS. White "M5StickS3" + "up: N s" on black, legible and
upright, seconds incrementing - user-confirmed on hardware. gfx auto-detected
RGB_565 (high byte first). Boot/run log `evidence/20260531-hw008-p1-text-boot.log`.

### HW-009 live telemetry pages

Verifies P2 live data + button page navigation.

Pass criteria:

- Four pages (HOME/IMU/POWER/DIAG) cycle with KEY1 (next) / KEY2 (prev); each
  info page shows a page-name header.
- The IMU page shows live accel X/Y/Z that track board orientation, with correct
  signs (a downward axis reads negative).
- Info-page refresh does not flash the whole panel (clear only on page change).

Result (2026-05-31): PASS - user-confirmed on hardware (all four pages present and
cycling, live IMU values with correct signs, no flicker). Boot/run log
`evidence/20260531-hw009-p2-pages-boot.log`.

### HW-010 battery readout (M5PM1 ADC, P3)

Verifies the P3 M5PM1 ADC integration: `status_sample()` reads VBAT via the
Zephyr ADC API on `m5pm1_adc` channel 1 (gain ADC_GAIN_1, ref ADC_REF_INTERNAL,
acq DEFAULT, 12-bit). The M5PM1 VBAT register already reports millivolts, so the
sample is used directly (no `adc_raw_to_millivolts`). PAGE_POWER and the HOME
`bat:` line show "VBAT/bat: %d mV" (or "n/a" on read failure / -1).

Pass criteria:

- PAGE_POWER shows a plausible VBAT value in mV (roughly 3000-4200 mV on
  battery) that tracks charge/load; HOME `bat:` shows the same.
- A read failure degrades to "n/a", not a crash.

Result (2026-06-01): PASS - runtime-verified on hardware. PAGE_POWER showed
`VBAT: 4182 mV` (matches the issue #4 ADC validation of ~4180 mV); HOME `bat:`
shows the same. The MFD-based L3B rail powered the LCD correctly (no dark panel),
confirming the idle-sleep + init-priority handling work on real silicon. Boot/run
log `evidence/20260601-hw010-p3-battery-boot.log`.

### HW-011 BLE advertising (manufacturer telemetry)

Verifies P4 connectable advertising with live manufacturer-data telemetry.

Pass criteria:

- A scanner sees "StickS3" advertising with manufacturer data (company 0xFFFF)
  whose decoded payload (uptime / battery mV / accel mg) is sensible and updates.

Result (2026-06-01): PASS - verified from the PC via bleak (Windows BLE): 26
adverts in 8 s, decoded uptime increments, battery ~4176-4188 mV (matches
HW-010), accel Z ~ +1020 mg (gravity). Evidence:
`evidence/20260601-hw011-012-p4-ble.md`.

### HW-012 BLE GATT (read + notify) and advertising restart

Verifies the connectable GATT telemetry service and that advertising resumes
after a client disconnects.

Pass criteria:

- A client connects, reads the telemetry characteristic, and receives ~1 Hz
  notifications with live values.
- Advertising resumes after disconnect (the device stays discoverable).

Result (2026-06-01): PASS - PC bleak connected, READ returned valid telemetry, 6
notifications at ~1 Hz (live uptime). A hardware-only bug was found: the device
stopped advertising after the first connect/disconnect (no restart). Fixed by
deferring bt_le_adv_start to a k_work (inline restart in the disconnect callback
returned -EAGAIN); after the fix a re-scan saw 28 adverts in 8 s following a
disconnect. Evidence: `evidence/20260601-hw011-012-p4-ble.md`.

### HW-014 Wi-Fi scan

Verifies the ESP32-S3 native Wi-Fi scan path end to end (gated `CONFIG_APP_WIFI`,
WPA2 build). The glue issues `NET_REQUEST_WIFI_SCAN` and feeds `SCAN_RESULT` /
`SCAN_DONE` into the pure dedupe+sort.

Pass criteria:

- `WIFI scan done: status=0` with a non-empty, BSSID-deduplicated, RSSI-sorted AP
  list (SSID + channel + RSSI + bars + security).

Result (2026-06-02): PASS — a scan returned `status=0 aps=24`, sorted strongest
first, distinct BSSIDs kept, security mapped (WPA2-PSK / Open / enterprise+other
→ Unknown), in a dense campus RF environment. SPIRAM off; the bundled ESP-IDF
supplicant (not hostap). Evidence: `evidence/20260602-wifi-h2-scan.log`.

### HW-015 Wi-Fi connect + DHCP

Verifies station association to a WPA2-PSK AP and obtaining a DHCP IPv4 lease.
Credentials come from a LOCAL, untracked overlay (`app/wifi-creds.local.conf`);
only the SSID is logged, never the passphrase.

Pass criteria:

- `connect result status=0` (CONNECTED) and a DHCP IPv4 address acquired.

Result (2026-06-02): PASS — serial shows `WIFI connecting to "<ssid>"` → `WIFI got
IPv4 192.168.50.49` → `WIFI connect result: status=0 state=2` (CONNECTED), stable,
with the background scan suppressed while associated. Reconnect is owned by the ESP-IDF supplicant and DHCP
by `CONFIG_ESP32_WIFI_STA_AUTO_DHCPV4`; the app FSM is a UI-state mirror only.
Evidence: `evidence/20260602-wifi-h3-connect.log`.

### HW-016 Audio capture (microphone, acoustic loopback)

Validates the ES8311 ADC / microphone path added for issue #6 (gated
`CONFIG_APP_AUDIO`). The on-board analog mic (MSM381A3729H9BPC) feeds the ES8311
MIC1 ADC; the SoC I2S0 captures it on RX (DIN G16). The driver's ADC register
values are reference-derived (ESP-ADF) and are first exercised on silicon here
(see Result below).

Method: an acoustic loopback. With `AUDIO_ROUTE_PLAYBACK_CAPTURE` and
`I2S_DIR_BOTH`, the app plays the 440 Hz beep on the speaker while simultaneously
capturing the mic, and prints the per-I2S-block RMS/peak of the captured samples
on serial. 0x44 = 0x08 keeps ASDOUT as plain ADC data with no digital DAC feedback
(ESP-ADF's capture default 0x58 would inject a digital copy of the DAC), so the
captured RMS spike is genuinely the acoustic mic, not a digital echo of the tone.

Preconditions:

- L3B rail (M5PM1 PYG2) powered — the mic and speaker share it; already up for
  the LCD.
- TX and RX driven off the same I2S master clock at the same 16 kHz rate (the
  ES8311 ADC and DAC share one clock tree; the single coefficient row covers it).

Pass criteria:

- The captured per-block RMS rises clearly when a LOUD external sound (a clap or
  speech) is made at the mic, versus the quiet floor, on serial and on the
  PAGE_AUDIO live bar. (The on-board 440 Hz beep is too weak to couple acoustically
  to the mic, so the external sound is the real stimulus, not the beep.)

Result (2026-06-06, HW-016d): **PASS.** A live mic monitor (full-duplex, amp OFF,
no beep) plus a loud external clap drove the captured RMS from ~0-6 (silent) to
12,000-30,000 with peak at full-scale 32767; quiet windows ~70-100 RMS (room
ambience). So the full analog chain — on-board mic → ES8311 ADC → I2S0 RX → DSP —
captures real acoustic audio, and PAGE_AUDIO is now a live mic-level meter (the
bar rises when you speak, falls when quiet). The earlier AUD-H2 `0x44 = 0x08`
"rms=0 during the beep" was a WEAK-ACOUSTIC-STIMULUS confound: the tiny on-board
440 Hz speaker barely couples to the mic, so a beep-only test reads the noise
floor regardless of mic health. It was NOT a mic/ADC fault — every ADC register
reads back exactly as written and matches the known-good M5 EchoBase / voicestick
init, and the `0x44 = 0x68` digital loopback (rms=4089/peak=5800) had already
verified ASDOUT + I2S0 RX + DSP. Issue #6 is RESOLVED. Evidence:
`evidence/20260606-hw016d-mic-works.log` (rms 0→30000 on a clap) + the PAGE_AUDIO
live-meter serial log + screen photo;
`evidence/20260605-hw016-audio-digital-loopback.log` (the prior 0x68 digital
proof).

Result (2026-06-06, HW-016e — PAGE_AUDIO live mic meter): **PASS.** The shipping
on-screen meter tracks sound live: speaking drove the on-device bar to `[####]`
with `rms=20680`, falling back to a low bar/RMS when quiet; the AUDIO header and
text stay clean and the device stays responsive on the page (it boots clean and
stays alive on the AUDIO page at the faster tick, no freeze observed in testing).
Getting there exposed a real hardware interaction (HW-016e): doing the
full-duplex capture inline in the UI render path corrupted the very next SPI
display write (the body rendered all black) and, run every tick, eventually wedged
I2S (device frozen, no serial). The fix is a dedicated capture thread that streams
continuously while the AUDIO page is up and only PUBLISHES the level; the UI thread
reads it and never touches I2S. Three follow-on fixes from the on-HW review: (1)
enable capture only AFTER the page is painted (and disable it before any other
page) so the AUDIO entry paint is not concurrent with the I2S session start — this
cleared residual header garbling; (2) read `mic_rms_peak` once so the bar and the
printed RMS always agree; (3) put the bar and RMS on separate lines (the 10 px font
fits only ~13 chars, so a combined line clipped the RMS to ~2 digits). Adversarial-
reviewed before flashing (`ready` and the level made volatile, the capture-thread
stack sized for the I2S/codec call depth). Evidence:
`evidence/PXL_20260606_032212870.MP~2.jpg` (`[####]` + `rms=20680`, clean header) +
the boot / `audio_init OK` serial log.

### HW-017 battery state-of-charge + power source (issue #8)

Validates the voltage-only fuel gauge (SDD 4.5.1): the `zephyr,fuel-gauge-composite`
SoC% over the M5PM1 VBAT, plus VIN-based external-power detection. Default build
(no overlay).

Method: read `fuel_gauge_get_prop(FUEL_GAUGE_RELATIVE_STATE_OF_CHARGE)` and the
raw VBAT (mV) and VIN (mV) each loop and print them on serial; the PAGE_POWER LCD
shows `bat: <mV>  <soc>%` and the power source.

Pass criteria:

- SoC% is plausible and consistent with VBAT against the LiPo OCV curve (a cell
  charged to ~4.18 V reads ~100%; the value falls monotonically as VBAT drops).
- Plugging / unplugging USB flips the power-source indicator (VIN rises to ~5 V
  with USB present, falls on battery), captured on serial.

Honesty limits: voltage-only SoC has no coulomb counter, no load compensation
(load sag under-reads), and the default curve saturates at 100% above 4.032 V; it
is an approximate gauge. "Currently charging" is not shown (no reliable M5PM1
charge-status read).

Result (2026-06-05): PASS (headless). Serial shows `bat=4170 soc=100 vin=5142`
stable: the `zephyr,fuel-gauge-composite` initialized and reports a real SoC
(100%, the expected flat top since VBAT ~4.17 V is above the 4.032 V curve top),
and VIN ~5.14 V on USB maps to the "USB 5V" source. The fuel gauge being non-`n/a`
also confirms the composite/voltage-divider init order is fine on this build. The
OCV interpolation across the curve is unit-tested (`tests/drivers/battery`, 4/4)
and upstream-tested; this run validates the integration + the top of the curve.
The LCD photo `evidence/PXL_20260605_070039537.MP.jpg` shows the PAGE_POWER
rendering on hardware: `VBAT: 4172 mV`, `SoC: 100%`, `src: USB 5V` (matching the
serial). Cosmetic note: the SoC bar `[####]` overflows the 135 px line width and
is clipped to `[##` on screen; the data is correct, only the bar glyphs run off
the edge. The on-battery `src: battery` text (VIN low when USB is unplugged) is
serial-inferred (VIN drops) but not separately photographed, since unplugging USB
drops the serial link. Evidence: `evidence/20260605-hw017-battery-soc.log`,
`evidence/PXL_20260605_070039537.MP.jpg`.

### HW-018 octal PSRAM (issue #13)

Validates that the on-board 8 MB octal SPIRAM is mapped and usable (see the SDD
Wi-Fi/SPIRAM note). Built with `overlay-psram.conf` (`CONFIG_APP_PSRAM`);
mutually exclusive with Wi-Fi.

Method: at boot `psram_selftest()` allocates 64 KB from the external
shared-multi-heap (`SMH_REG_ATTR_EXTERNAL`), confirms the buffer is in external
RAM (`esp_ptr_external_ram`), writes a position-dependent byte pattern, reads it
back, and logs the result on serial.

Pass criteria:

- The linker maps an 8 MB `ext_dram_seg` (build-level evidence the octal PSRAM
  is enabled).
- Serial shows `psram: octal SPIRAM mapped; 65536 B external R/W verified OK`
  with no external-alloc / not-in-external-RAM / byte-mismatch errors.

Result (2026-06-11): **PASS.** Build-verified (CI `build (psram)` green, map
shows `ext_dram_seg 8 MB`) and HW-verified on a real StickS3: the boot log shows
`Found 8MB PSRAM device` / `Speed: 40MHz`, then
`psram: octal SPIRAM mapped; 65536 B external R/W verified OK`, and the device
stays alive afterwards (the early self-test did not hang). Evidence:
`evidence/20260611-hw018-psram-selftest.log`.

## Evidence filenames

```text
evidence/YYYYMMDD-HHMM-build.log
evidence/YYYYMMDD-HHMM-flash.log
evidence/YYYYMMDD-HHMM-serial.log
evidence/YYYYMMDD-HHMM-photo.jpg
evidence/YYYYMMDD-HHMM-video.mp4
```

## Results snapshot (2026-05-30)

Runtime-verified on a physical StickS3 (serial logs in `evidence/`):

- HW-001 boot/console: PASS.
- HW-002 buttons: PASS (GPIO level + gpio-keys input events, `BUTTON code=2`).
- B-3 regulator disable: PASS on HW (backlight blinks off/on via regulator API).
- HW-003 LCD: PASS (color fill; needs M5PM1 L3B rail driver).
- HW-004 BMI270: PASS (gravity tracks across axes).

Evidence (per `CONTRIBUTING.md`): build/flash/serial logs under `evidence/`, plus
LCD photos `evidence/PXL_20260529_2351*.jpg` (panel lit, cycling colours). Audio/
IR/full power-management remain roadmap and must not be claimed until they have
their own captured evidence.

The new M5PM1 regulator lives in an out-of-tree module (`drivers/`,
`dts/bindings/`, `zephyr/module.yml`); `scripts/build_m5sticks3.sh` adds it via
`ZEPHYR_EXTRA_MODULES`, so a normal `west build` compiles it.
