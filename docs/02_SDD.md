# Software Design Document — M5StickS3 Zephyr Enablement

## M5PM1 charger and power status (2026-12-07, issue #1)

The optional `m5stack,m5pm1-charger` child uses Zephyr's charger API and the
upstream MFD/GPIO drivers. Initialization configures CHG_STAT as an input and
preserves the existing charge-enable setting. Explicit charge control updates
only PWR_CFG (0x06) bit 0 through the MFD's serialized masked-write API.
Charge-current and voltage programming remain unsupported.

PWR_SRC (0x04) is a bitmap: bit 0 = 5VIN, bit 1 = 5VINOUT, bit 2 = VBAT-node
valid. Multiple bits may be set. VBAT-node voltage does not prove a physical
battery is present. The charger exposes raw source bits and CHG_EN readback as
custom properties; external-source presence also maps to CHARGER_PROP_ONLINE.
CHG_STAT is M5PM1 GPIO0, active low, and supports charging/not-charging only.
Read errors propagate; no full, discharging, health or current state is inferred.
The register definitions and wiring follow the
[M5PM1 datasheet](https://m5stack-doc.oss-cn-shenzhen.aliyuncs.com/1207/M5PM1_Datasheet_EN.pdf)
and [M5Unified's StickS3 status path](https://github.com/m5stack/M5Unified/blob/fb20bf98cf73416bf15e004cd4b2237972900f7d/src/utility/Power_Class.inl#L4051-L4065).

`CONFIG_APP_POWER_STATUS` defaults to off and adds source, charge-status and
enable-bit readback to the POWER page. Each failed property read is shown as
unavailable. An additional default-off `CONFIG_APP_CHARGE_CONTROL` exposes
explicit shell commands for enable/disable, with readback and error reporting.
No command changes charging limits, external boost or peripheral rails.
Board operation remains unverified until the issue's hardware acceptance run.
The existing voltage-only SoC path uses the explicit `_PCT` fuel-gauge property
and value member supported by the pinned workspace.

## Optional IR RMT backend (2026-12-07, issue #9)

`CONFIG_APP_IR_RMT` selects a pulse_io transport behind the existing IR app
API. The legacy LEDC/GPIO path remains the default. The RMT profile is pinned
to Zephyr `9803fa3e031fcd012b224bc8642635872b21db05`; the ordinary workspace pin
does not contain this backend. This profile uses upstream drivers directly,
without loading the legacy ES8311 module/binding. The app-specific amplifier
binding lives under the app so both workspace profiles can discover it.
TX uses RMT_OUT0/G46 (channel 0) and RX uses
RMT_IN0/G42 (channel 4). Capabilities and channel configuration are checked.

TX uses a 1 MHz symbol clock, 38 kHz carrier and 33% duty with low idle. RX
captures the already-demodulated active-low envelope at 1 MHz, with a 12 ms
idle threshold and 50 us glitch filter. Pure pulse conversion reuses the NEC
codec and validates polarity, bounds, complete frames and stop marks. Repeat
frames update the count only after a complete frame established an address.

A dedicated RX thread and a transport mutex serialize blocking capture and
transmit. Buffers have static lifetime, including timeout/error paths. A failed
stop disables the backend rather than reusing a possibly active buffer.
Non-timeout receive errors delay the next capture by 20 ms, avoiding a busy
retry loop if a driver repeatedly fails immediately.
Counters and the last received frame use short protected updates. No ISR
performs decoding or application I/O, and TX does not lock the scheduler.

The profile excludes the audio app and explicitly disables the amplifier for
RX. It makes no boost or charging writes; the IR supply direction must be
established separately. Successful builds/tests do not establish optical
operation. Board timing and receive/decode acceptance remain deferred.

## Standalone power baseline (2026-12-07, issue #12)

The power diagnostic builds separate idle, light-sleep and deep-sleep images
against the ordinary pinned workspace. It does not start the display, audio,
Grove scans or radio demos. The M5PM1 MFD keeps I2C idle shutdown disabled;
the diagnostic reads and logs power/GPIO settings without changing charging,
boost or rail states. Matching baseline/light images retain the same setup.

Light sleep uses Zephyr PM with RTC-timer wake. PM entry/exit counters and
wake-cause telemetry describe policy activity, without claiming measured power
savings. Deep sleep explicitly arms a bounded timer and active-low G11/G12
inputs, refuses entry while a key is held, and reports the cause after reboot.
The app checks ESP32 EXT1 and timer arming errors directly; the GPIO driver's
configuration return does not propagate every underlying wakeup error.
It does not shut down the M5PM1 or the SoC's supply. An optional quiet build
removes console/log traffic for later current measurements.
The light diagnostic holds a standby policy lock until its PMIC and wakeup
checks succeed, retaining that lock on preparation failure.

Rail optimization is a separate measured stage: stop dependent I/O before
gating rails, verify restore behavior, and compare the same board/supply/test
conditions. Hardware wake and current measurements remain deferred.

## Grove Port.A integration (2026-12-04, issue #11)

- `CONFIG_APP_GROVE` defaults to off. Its configuration and devicetree overlays
  enable I2C1 at 100 kHz, separate from the internal I2C0 bus. The external
  default is SDA GPIO9 / SCL GPIO10, following the
  [M5Unified StickS3 pin table](https://github.com/m5stack/M5Unified/blob/fb20bf98cf73416bf15e004cd4b2237972900f7d/src/M5Unified.inl#L98-L104).
  The connector is programmable; these are software-selected roles.
- Entering the GROVE page requests one scan. A dedicated thread probes only
  non-reserved 7-bit addresses (0x08–0x77) with address-only writes, without
  register payloads. It does not run in an input callback or the UI thread.
  A concurrent request returns `-EBUSY`; a missing controller returns `-ENODEV`.
- A mutex protects complete result snapshots. Each new request clears old
  addresses. ACKs are sorted by address; NACK-like `-EIO`/`-ENXIO` results are
  skipped, and other errors stop the scan and preserve partial results with
  their error code. An ACK identifies an address, not a device model.
- The page shows the count and a bounded address preview; serial logs retain
  every ACK and any scan error. Leaving and re-entering requests another scan.
  No connector power, charger or PMIC settings are changed.
- Native tests and firmware builds establish software behavior only. Issue #11
  remains open until an external device is detected on a physical StickS3 with
  build, flash, serial and photo/video evidence.
- CI artifacts must retain the generated `.config` alongside linker maps and
  test logs. Uploads include hidden files from the dedicated build-output
  directories so configuration evidence survives container removal.

## Upstream publication gates (2026-11-28)

Gate scripts must refuse to report a clean result when GitHub data, JSON
parsing, or fork-ref discovery fails. Read every comment and review page,
check the PR head before and after the vote probe, and preserve individual
approvals even when the aggregate verdict still requires more reviews.
An explicit approval-dismissal override must not bypass a failed probe.

GitHub metadata and local Git probes are read-only. `verify.sh` runs the
real scripts against isolated command fixtures without upstream access.

## Upstream tracking maintenance (2026-11-28)

Use the upstream StickS3 board and the existing M5PM1 and pulse_io drivers as
the baseline for remaining integration. Describe merged, pending and local
work separately. Preserve the revision and limits of historical hardware
evidence; a current documentation update does not establish a new board run.
The following section records the separate ES8311 code synchronization.

## ES8311 module synchronization (2026-11-28)

Use the merged Zephyr codec and binding at `bc833f469ee6`, with the test-local
emulator layout from PR #126135 (`0acb9c0a6f50`). Keep the driver and test
sources byte-identical to that follow-up. The module needs an explicit
`AUDIO_CODEC` dependency and `testcase.yaml` for its pinned Zephyr workspace;
the emitter removes only that dependency for upstream use. Retain the
driver's legacy output callbacks alongside its direction-aware API.
The app must explicitly start RX for loopback, metering and recording. Start
the I2S transport before unmuting its codec directions, and mute those owned
directions before dropping their clocks. Roll back a failed start through the
same stop path. Keep a small shared start/stop helper so its real ordering can
be tested with the codec emulator and a fault-injected I2S backend. This
synchronization does not establish new audio hardware behavior.
The rate sweep reports an error from switching the amplifier off. It still stops
the codec and I2S, and it returns an earlier error if there was one.
The I2S stress canary reads and frees only the blocks it got. It fails the test when
it got fewer than were free.
The stress test passes only when both slabs are full at the end.

## 1. Purpose

Provide a reproducible Zephyr board-port and validation project for M5Stack StickS3 / M5StickS3 K150.

## 2. Design constraints

- Must use upstream Zephyr mechanisms: board directory, devicetree, Kconfig, samples/tests.
- Must avoid custom SoC code unless absolutely necessary.
- Must preserve a path to upstream contribution.
- Must distinguish scaffolded support from physically verified support.
- Must keep contributor instructions concise and tool-agnostic (`CONTRIBUTING.md`).

## 3. Board naming decision

Initial local board target: `m5stack_sticks3`.

Rationale:

- Consistent with existing Zephyr M5Stack names such as `m5stickc_plus`, `m5stack_cores3`, `m5stack_atoms3`, and `m5stack_stamps3`.
- Avoids ambiguous `m5stick_s3` spelling until upstream maintainers give naming feedback.

## 4. Main design components

### 4.1 Board definition

Path: upstream Zephyr, `boards/m5stack/m5stack_sticks3/` (landed as PR #110205).
This tree carries only what upstream does not describe, in
`app/boards/m5stack_sticks3_esp32s3_procpu.overlay`.

The board follows the Zephyr Hardware Model v2 (HWMv2) layout used by the
nearby upstream ESP32-S3 M5Stack boards (`m5stack_atoms3`, `m5stack_stamps3`,
`m5stack_cores3`). ESP32-S3 is dual-core, so the board exposes `procpu` and
`appcpu` qualifiers (`m5stack_sticks3/esp32s3/procpu`).

Required files:

- `board.yml`
- `board.cmake`
- `Kconfig`
- `Kconfig.defconfig`
- `Kconfig.m5stack_sticks3` (selects `SOC_ESP32S3_PICO_N8R8`)
- `m5stack_sticks3-pinctrl.dtsi`
- `m5stack_sticks3_procpu.dts` / `_procpu.yaml` / `_procpu_defconfig`
- `m5stack_sticks3_appcpu.dts` / `_appcpu.yaml` / `_appcpu_defconfig`
- `doc/index.rst`

The SoC base is `espressif/esp32s3/esp32s3_pico_n8r8.dtsi` (ESP32-S3-PICO-1-N8R8,
8 MB flash + 8 MB PSRAM), confirmed against the local Zephyr 4.4 tree.

### 4.2 Devicetree responsibilities

The DTS should describe:

- chosen console and shell on `&usb_serial` (ESP32-S3 native USB Serial/JTAG).
- GPIO keys for G11 (KEY1) and G12 (KEY2).
- LCD on `spi2` via a `zephyr,mipi-dbi-spi` controller with an ST7789P3 panel
  using the `sitronix,st7789v` driver. The current Zephyr ST7789V binding
  requires a MIPI-DBI parent and `mipi-mode`/`ram-param`/`rgb-param`, so the
  obsolete direct-SPI form from the v0.1 scaffold is not used.
- I2C0 bus on G47 (SDA) / G48 (SCL) with BMI270 at 0x68. The app overlay adds
  M5PM1 (0x6e), using the upstream MFD/GPIO/ADC drivers, and ES8311 (0x18),
  using the project codec module. Charge/status integration remains pending;
  see [the current upstream plan](07_UPSTREAM_PLAN.md).
- I2S (ES8311 audio) is enabled as of v0.6. IR uses the IR TX LED (G46) and the
  IR receiver (G42), using LEDC PWM for TX and GPIO edges for RX. Integration
  with upstream pulse_io/RMT remains pending (issue #9).

Peripherals are enabled incrementally per milestone: boot/console + buttons +
BMI270 first; LCD and experimental peripherals are added in their own steps.

### 4.3 Application validation

Path: `app/`

The initial app must:

- print boot banner and build metadata.
- check `gpio-keys` readiness if available.
- check BMI270 readiness if the devicetree node is enabled.
- show a simple LCD page if display is enabled.
- fail gracefully if optional devices are not ready.

### 4.4 Testing design

- Host tests validate repository structure, file naming, and pin table consistency.
- Twister build-only tests validate compileability once Zephyr is available.
- Hardware validation uses a manual evidence checklist.

The M5PM1 emulator keeps the last value written to each register until
`emul_m5pm1_reset_log()`. Seeding a register and a failed transfer do not count as
writes.

### 4.5 M5PM1 PMIC driver (out-of-tree module)

The LCD/MIC/SPK power domain ("L3B") is gated by the M5PM1 PMIC (I2C 0x6e) via
its GPIO2 (PYG2), not by an ESP32 GPIO. Zephyr has no M5PM1 driver, so the repo
ships one as an out-of-tree module:

- `zephyr/module.yml` + top `CMakeLists.txt`/`Kconfig` register the repo as a
  Zephyr module (`dts_root: .`), pulled in via `ZEPHYR_EXTRA_MODULES`.
- As of P3 the board models the M5PM1 as the upstream-style MFD tree vendored
  from Zephyr PR #109961: an MFD parent (`m5stack,m5pm1`, `pmic@6e`) with a GPIO
  child (`m5stack,m5pm1-gpio`, `ngpios = <5>`) and an ADC child
  (`m5stack,m5pm1-adc`, `#io-channel-cells = <1>`, channel 1 = VBAT). Drivers:
  `drivers/{mfd,adc,gpio}/{mfd,adc,gpio}_m5pm1.c` + matching
  `dts/bindings/{mfd,adc,gpio}/m5stack,m5pm1*.yaml`.
- The L3B rail is now a top-level `regulator-fixed` (`lcd_power`) whose
  `enable-gpios = <&m5pm1_gpio 2 GPIO_ACTIVE_HIGH>`, `regulator-boot-on`,
  `startup-delay-us = <100000>`. This supersedes the interim single-rail
  `m5stack,m5pm1-l3b-regulator` driver + binding, which were removed once the
  MFD path was hardware-verified (HW-010); the board no longer needs an
  M5PM1-specific regulator driver.

Init-priority contract (critical, HW-003 power-before-init): because the L3B
`regulator-fixed` enables through the MFD gpio child, it must init *after* that
gpio child and *before* the display. The `regulator-fixed` default (75) runs
before the gpio child (82), so the enable-gpio write would fail and the LCD
would stay dark. `app/prj.conf` therefore sets
`CONFIG_REGULATOR_FIXED_INIT_PRIORITY=83`, giving the POST_KERNEL order
I2C(50) < MFD(80) < ADC_M5PM1(81) < GPIO_M5PM1(82) < regulator-fixed(83) <
display(85). Verified against the linker `SORT` on the priority-encoded init
sections and the generated `.config`.

Upstream note: the MFD/GPIO/ADC drivers and bindings track Zephyr PR #109961 and
are removed once it merges. See `docs/07_UPSTREAM_PLAN.md`.

M5PM1 telemetry limit (verified 2026-06-01 against the official register map, the
datasheet, PR #109961's scope, and Espressif's StickS3 driver — four independent
sources): the M5PM1 ADC exposes **voltages only** (VREF/VBAT/VIN/5VINOUT + an
internal temperature + two GPIO analog inputs). There is **no battery-current,
charge-current, coulomb-counter or state-of-charge register** anywhere in the
map. So battery *current* and a per-power-state current dataset (issue #4, folded
into the full-PMIC RFC #1) are not obtainable on-device; they can only come from
an external USB meter (coarse, whole-board) or a host-side VBAT→SOC estimate.
What the chip does expose for power control is a charge-enable bit (PWR_CFG 0x06
b0), a battery low-voltage cutoff (BATT_LVP 0x08), a power-source readback
(PWR_SRC 0x04: 5VIN/5VINOUT/BAT) and battery insert/remove events (IRQ 0x41).
Any "full PMIC" work is therefore charge-enable + power-source/insertion status,
not a fuel gauge.

#### 4.5.1 Battery state-of-charge (issue #8, voltage-only OCV fuel gauge)

Because the M5PM1 exposes voltages only (no SoC register, above), a battery
percentage is derived externally with the standard upstream Zephyr
`zephyr,fuel-gauge-composite` (voltage-only open-circuit-voltage lookup), so no
new driver is written. The data path is:

```
m5pm1_adc ch1 (VBAT, mV) -> vbatt (voltage-divider, UNITY) -> fuel_gauge
   (zephyr,fuel-gauge-composite) -> fuel_gauge_get_prop(RELATIVE_STATE_OF_CHARGE)
```

- `vbatt` is a `compatible = "voltage-divider"` sensor wrapping
  `io-channels = <&m5pm1_adc 1>`. The divider is UNITY: `output-ohms = <1>` and
  `full-ohms` is OMITTED, which is the binding's documented passthrough ("if
  full-ohms is absent the unscaled voltage is returned"); the sensor reports
  `SENSOR_CHAN_VOLTAGE` in microvolts. The unit math is exact because the M5PM1
  ADC reports true millivolts with `ref_internal = 4096 mV` at 12-bit, so
  `adc_raw_to_microvolts(raw_mv) = raw_mv * 4096/4096 * 1000 = raw_mv * 1000`.
- `fuel_gauge` is `zephyr,fuel-gauge-composite` with `source-primary = <&vbatt>`,
  `device-chemistry = "lithium-ion-polymer"`,
  `ocv-capacity-table-0 = <BATTERY_OCV_CURVE_LITHIUM_ION_POLYMER_DEFAULT>` (the
  in-tree 11-point microvolt curve from `dt-bindings/battery/battery.h`), and
  `charge-full-design-microamp-hours = <250000>` (the 250 mAh cell).
  `fuel-gauge-channels` is left UNSET so the composite queries the generic
  `SENSOR_CHAN_VOLTAGE` the voltage-divider implements (setting it true would
  request `SENSOR_CHAN_GAUGE_VOLTAGE`, which the voltage-divider rejects with
  `-ENOTSUP`). The composite tries the source's gauge SoC channel, gets
  `-ENOTSUP`, and falls back to `battery_soc_lookup(ocv_table, voltage)/1000`.
- The app reads the percentage with
  `fuel_gauge_get_prop(dev, FUEL_GAUGE_RELATIVE_STATE_OF_CHARGE, &val)` ->
  `val.relative_state_of_charge` (0-100).

Accuracy is bounded and stated honestly: this is voltage-only SoC with no coulomb
counter, so it is approximate, has no load compensation (a current draw sags VBAT
and under-reads), and ideally wants a rest period for a true open-circuit
reading. The default LiPo curve tops at 4.032 V, so a freshly charged cell
(~4.18 V on this board) reads a flat 100% until it drops below 4.03 V. A
board-profiled curve is a future refinement.

Power source: "on external power vs battery" is shown from the M5PM1 VIN reading
(`m5pm1_adc` channel 2): VIN above a threshold means USB/5V is present. The chip
also has the precise `PWR_SRC 0x04` enum (5VIN/5VINOUT/BAT), used as a follow-up;
a clean "currently charging" status is not reliably exposed, so charge-state is
out of scope (not claimed).

### 4.6 Comprehensive demo application architecture (v0.6)

The v0.6 release evolves `app/` from the single-file validation loop into a
modular, multi-page demo that showcases the whole board: a live LCD dashboard
(uptime, battery, IMU), button-driven page navigation, BLE telemetry, and audio.
It is built in hardware-verified phases (P0-P6).

Module layout under `app/src/`:

- `main.c` — thin: init devices, then a single loop `status_sample -> ui_render
  (current page) -> [ble_update] -> sleep`. No heavy work in callbacks.
- `pages.h` — `enum app_page` + an `atomic_t` current-page index; buttons advance
  it via the input callback, which only updates the atomic and never draws.
- `status.{c,h}` — `struct app_status` (uptime, battery mV, IMU accel, readiness)
  + `status_sample()` gathering all telemetry once per loop.
- `ui.{c,h}` (+ later `gfx.{c,h}` / `font.{c,h}`) — page rendering and the RGB565
  text blitter.
- `ble.{c,h}` (gated `CONFIG_APP_BLE`) and `audio.{c,h}` (gated `CONFIG_APP_AUDIO`)
  — optional features kept off the default/CI build so it stays blob-free.

The comprehensive demo lives in-repo as a showcase; upstream contributions stay
small and separate (board port, ES8311 codec, M5PM1 MFD/ADC). Feature gating keeps
the default build blob-free and green; BLE/audio builds require their overlay
config and `west blobs fetch hal_espressif`.

The heartbeat prints the minus sign of accelerations between -1 and 0, where the
integer part of the `sensor_value` is 0.

### 4.7 Text rendering (RGB565 font blitter)

The demo renders text without a heavy GUI library. CFB (Zephyr's character
framebuffer) is monochrome-only and cannot drive the RGB565 ST7789, so the app
ships a small blitter (`app/src/gfx.c`) that expands a vendored CFB monochrome
glyph table (`app/src/font.c`, `cfb_font_1016` 10x16, Apache-2.0, attributed)
into RGB565 and pushes it via `display_write`. `gfx_init()` reads
`display_get_capabilities()` to pick RGB_565X (high byte first) or RGB_565 (low
byte first).
Drawing stays off when unblanking fails. `-ENOSYS` is not a failure: it means
that the driver has no blanking control.
Every write starts from a zeroed descriptor.
A glyph at the edge of the panel is packed to its visible pixels.
Buffers are a one-row fill buffer plus a one-glyph buffer (no full
framebuffer), leaving SRAM headroom for the BT stack. LVGL remains a heavier
fallback only if richer UI is ever needed.

### 4.8 Button input and page navigation

Buttons advance the active page through the Zephyr `input` subsystem, not by
polling in the render loop. `pages.h` holds an `atomic_t` current-page index;
the `gpio-keys` input callback only updates that atomic (KEY1 = next, KEY2 =
prev, wrapping) and posts a semaphore that wakes `main.c`, so a press is
reflected on the next frame without busy-waiting. The callback never draws — all
rendering stays on the main loop — which keeps ISR/callback context minimal and
avoids re-entrancy against `display_write`.

### 4.9 ES8311 audio (gated `CONFIG_APP_AUDIO`)

Optional audio output via the on-board ES8311 codec, kept entirely off the
default build (`app/src/audio.c` is compiled only with `overlay-audio.conf`,
and every line is also under `#ifdef CONFIG_APP_AUDIO`).

- Codec driver: an in-repo ES8311 driver (`drivers/audio/es8311.c`) implemented
  against the Zephyr **audio codec API** (`zephyr/audio/codec.h`):
  `audio_codec_configure()` / `start_output()` / `set_property()`. I2C control
  is at 0x18; the codec runs MCLK-derived-from-BCLK so no separate MCLK pin is
  needed. `configure()` handles the playback (DAC), capture (ADC) and combined
  `PLAYBACK_CAPTURE` routes. This driver is also the standalone upstream
  candidate (task #21).
- Codec board policy + contracts: three board choices are devicetree properties on
  the `es8311` node — `everest,mono-dac-source`, `everest,mic-pga-gain-db`,
  `everest,output-mode` — and the StickS3 node sets none, taking the HW-verified
  defaults (left slot / 30 dB / headphone). Two contracts the driver enforces: the
  codec is always the I2S clock **TARGET** (the SoC drives BCLK/LRCK, so the codec cfg
  must pass `TARGET | TARGET`, not the host's CONTROLLER role), and `configure()`
  leaves the DAC muted — `start_output()` is the first unmute.
- Playback data path: SoC I2S0 as master (16 kHz / 16-bit, standard I2S) →
  ES8311 DAC → AW8737 speaker amp. (`audio_beep()` is the HW-006-verified playback
  primitive; the AUDIO page itself is a mic meter and does not beep.)
- PAGE_AUDIO live mic meter: a dedicated capture thread (`audio_capture_thread`),
  enabled only while the AUDIO page is up (`audio_capture_set()` from main.c), runs
  ONE continuous full-duplex session (amp off, silent TX) and publishes the peak
  RMS of each ~128 ms window to `mic_rms_peak`; the UI thread only READS that level
  and draws a 0-4 bar (`audio_level_bars()`), so the bar tracks sound live and
  falls when quiet. The UI never touches I2S — this shape is forced by HW-016e:
  a full-duplex capture run inline in the render path corrupted the very next SPI
  display write (black body) and eventually wedged I2S, whereas a continuous
  capture in its own thread (UI reads only) keeps the SPI display stable. Capture
  is gated to the page (one START on enter, one DROP on leave) and enabled only
  AFTER the AUDIO page is painted, so the entry paint is not concurrent with the
  I2S session start (the leave-time DROP can briefly overlap the next page's clear,
  which is harmless as it is then overwritten). The loop ticks 250 ms on this page (vs 1 s) for a smooth
  bar; bar and RMS come from one `mic_rms_peak` read and sit on separate lines (the
  10 px font fits ~13 chars on the 135 px panel).
- Capture data path (issue #6): on-board analog MEMS mic (MSM381A3729H9BPC) →
  ES8311 MIC1 ADC → SoC I2S0 RX (DIN G16). The driver's ADC block programs a
  differential analog MIC1 (0x14 = 0x1A, LINSEL=1; the ES8311 analog input is
  differential-only), ADC power (0x0E), ADC serial-out format (0x0A),
  ~0 dB ADC volume (0x17) and an ADC high-pass filter (0x1B/0x1C, cancels the
  digital DC offset), with 0x44 = 0x08 keeping ASDOUT as plain ADC data
  (no digital DAC feedback; ESP-ADF's capture default 0x58 mixes a digital DAC
  copy into the captured stream, which we avoid). The analog PGA is at 30 dB max,
  tunable in the follow-up if it clips. Capture is always-on once configured (no
  per-stream codec start), matching the in-tree wm8904/da7212 pattern. The ADC
  register values are reference-derived (ESP-ADF) and read back exactly as
  written (matching the known-good M5 EchoBase / voicestick mic init). HW-016d
  (2026-06-06): the on-board analog mic capture is **HW-VERIFIED WORKING** — a
  live mic monitor (full-duplex, amp off, no beep) plus a loud external clap drove
  RMS from ~0-6 (silent) to 12,000-30,000 with peak at full-scale 32767. The
  earlier `0x44 = 0x08` "rms=0 during the beep" was a WEAK-ACOUSTIC-STIMULUS
  confound (the tiny on-board 440 Hz speaker barely couples to the mic), NOT a
  mic/ADC fault; the `0x44 = 0x68` digital-mux loopback (rms=4089/peak=5800) had
  already verified ASDOUT + I2S0 RX + the capture DSP. So the full chain (analog
  mic → ES8311 ADC → I2S0 RX → DSP) is verified and issue #6 is resolved. See
  `evidence/`.
- Amp enable: the AW8737 is gated by M5PM1 PMIC GPIO3 (PYG3, `sound_amp` /
  `amp-gpios`), driven through the **MFD gpio child** with a per-pin
  read-modify-write so toggling PYG3 preserves the neighbouring PYG2/L3B bit
  (the LCD rail). The amp is driven high ONLY for the duration of a beep
  (anti-pop, speaker muted at rest). The mic and speaker share the L3B rail
  (PYG2), so capture needs L3B powered (already up for the LCD).
- Clock: the codec derives its master clock from BCLK, not from an MCLK pin (the
  board does not wire one). With a 16-bit stereo frame that is 256 * Fs at every
  rate, so one register set serves 8 kHz - 48 kHz. The driver therefore rejects a
  non-zero `mclk_freq` (it would describe a clock on no pin) and word sizes other
  than 16 bits (24- or 32-bit frames would put the master clock at 384 * Fs or
  512 * Fs and silently mis-clock the codec). Both constraints are in the binding.
- Test: `tests/drivers/audio/es8311` (native_sim ztest, 72/72) covers chip-ID
  read (a foreign id is fatal), the playback and capture configure sequences +
  write ordering, the route transitions (the unused converter is powered DOWN),
  a failed `configure()` leaving no route, volume/mute,
  unsupported-route/format rejection, and I2C-error propagation.

### 4.10 BLE telemetry (gated `CONFIG_APP_BLE`)

Optional Bluetooth LE telemetry (`app/src/ble.c`, compiled only with
`overlay-ble.conf`; all code also under `#ifdef CONFIG_APP_BLE`). The default
build keeps `CONFIG_BT` OUT so it stays **blob-free and CI-green**; the BLE
build pulls the Espressif controller HAL blob and requires
`west blobs fetch hal_espressif`.

- Advertising: connectable + scannable legacy advertising carrying flags, the
  device name ("StickS3"), and manufacturer-specific data (company 0xFFFF) with
  a packed little-endian payload — uptime (s), battery (mV), accel X/Y/Z
  (milli-g) — so a scanner sees live telemetry without connecting.
- GATT: one custom 128-bit primary service with a telemetry characteristic
  (READ + NOTIFY) plus its CCC, pushing the same payload at ~1 Hz to subscribers.
- Advertising restart: after a client disconnects, advertising is restarted from
  the system workqueue (`k_work`), NOT inline in the disconnect callback —
  calling `bt_le_adv_start()` there returns `-EAGAIN` before the connection
  context is freed, which silently left the device non-discoverable. Deferring
  to `k_work` fixes it (found on hardware, HW-012).

A GATT read or an advertising restart can interrupt a telemetry update. Both copy the
telemetry under a spinlock, release it, and pass the copy to the Bluetooth API.

### 4.11 IR transmit + receive (gated `CONFIG_APP_IR`)

Optional consumer-IR (NEC) over the on-board IR TX LED (G46) and IR receiver
(G42), kept off the default build (`app/src/ir.c` compiled only with
`overlay-ir.conf`; all code under `#ifdef CONFIG_APP_IR`). Uses no binary blobs.

The current app uses LEDC and GPIO edges. Upstream pulse_io/RMT support is
described in [the upstream plan](07_UPSTREAM_PLAN.md#ir-and-rmt); issue #9
tracks its integration. The existing implementation is:

- TX: the ESP32-S3 **LEDC** PWM (`espressif,esp32-ledc`, `&ledc0` channel on
  G46) generates the ~38 kHz carrier (APB 80 MHz / 11-bit ≈ 37.9 kHz, ~33%
  duty). The NEC envelope (9 ms lead, 4.5 ms space, 560 µs base bit unit) is
  produced by gating the carrier duty 0↔N from the CPU with `k_busy_wait()`
  (NEC tolerates ~±20%; IRQs are briefly masked per frame to bound jitter).
- RX: a plain **GPIO edge interrupt** on G42 (the ESP32 MCPWM capture path was
  tried first but drops edges during the fast 67 ms NEC burst). Each edge is
  timestamped with the cycle counter; the level that just ended becomes a mark
  (low) or space (high), and an app-side state machine feeds (mark, space) pairs
  to the NEC decoder. RX is suspended during a TX burst (the device must not
  receive its own carrier, and the RX ISR would otherwise jitter the TX timing).
- Pure-logic split for testability: `app/src/nec.c` holds `nec_encode()` and a
  tolerance-based `nec_decode()`, unit-tested on native_sim
  (`tests/drivers/ir_nec`) with synthetic ideal/jittered/invalid vectors — the
  carrier gating and the capture callback are thin shells around these.
- The AW8737 speaker amp must be OFF during IR receive (vendor warning); it is
  already off at rest (only high during a beep), so the only rule is "do not beep
  while capturing" — no change to the audio gating.
- Demo: entering the PAGE_IR page transmits one test NEC frame (phone-camera
  visible); the page shows the TX/RX counts, the last decoded NEC `addr:cmd`, and
  an "IR act" edge counter that ticks up for ANY remote (any protocol), so a
  non-NEC remote still visibly registers.
- Status (2026-06-01): TX and RX both runtime-verified on hardware. TX emits NEC
  (loopback + phone camera). The G42 receiver works: a real remote produced ~10k
  edges in 40 s (so it receives external IR of any protocol), and the NEC decoder
  recovers addr/cmd from an on-device TX->RX loopback. Decoding non-NEC protocols
  (RC5/RC6/SIRC/...) is out of scope - Zephyr has no IR subsystem to host protocol
  decoders; NEC is the supported reference protocol and other remotes still
  register on the "IR act" counter. See TDD HW-005.

The GPIO receiver ignores a NEC repeat until it has decoded a frame, because a repeat
carries no address or command. A spinlock protects the last frame, so the address and
the command that are read belong together.

### 4.12 Wi-Fi station: scan + connect (gated `CONFIG_APP_WIFI`)

Optional ESP32-S3 native Wi-Fi in station mode, kept off the default build
(`app/src/wifi.c` + `wifi_glue.c` compiled only with `overlay-wifi.conf`; all
code under `#ifdef CONFIG_APP_WIFI`). Mutually exclusive with BLE — Wi-Fi + BLE
coexistence is not a validated Zephyr configuration on the ESP32-S3, enforced by
`APP_WIFI depends on !APP_BLE`, `overlay-wifi.conf` forcing `CONFIG_APP_BLE=n`,
and a `BUILD_ASSERT(!(IS_ENABLED(CONFIG_WIFI) && IS_ENABLED(CONFIG_BT)))` in
main.c. Needs the `hal_espressif` blob (already fetched for BLE).

- Driver / supplicant: the in-tree `drivers/wifi/esp32` driver (DT
  `espressif,esp32-wifi`, `&wifi` enabled by `overlay-wifi.overlay`) with its
  bundled ESP-IDF supplicant — NOT Zephyr's hostap `CONFIG_WIFI_NM_WPA_SUPPLICANT`
  (the two conflict). WPA2-PSK only; WPA3-SAE does not build against this
  workspace's tf-psa-crypto. SPIRAM left off (it breaks Wi-Fi on R8); the
  on-board 8 MB octal PSRAM is instead enabled by the separate,
  mutually-exclusive `overlay-psram.conf` (issue #13, `CONFIG_APP_PSRAM`):
  `CONFIG_ESP_SPIRAM`/`SPIRAM_MODE_OCT` map it as an external shared-multi-heap
  region, `app/src/psram.c` runs a boot self-test (external alloc + R/W verify +
  `esp_ptr_external_ram`), and `CONFIG_APP_PSRAM depends on !APP_WIFI` plus a
  `BUILD_ASSERT(!(CONFIG_ESP_SPIRAM && CONFIG_WIFI))` keep PSRAM and Wi-Fi from
  ever being built together.
- Pure-logic split for testability: `app/src/wifi.c` holds config validation,
  security/RSSI/bars labels, scan dedupe (by BSSID, keep strongest) + RSSI sort,
  and a connection state machine, unit-tested on native_sim
  (`tests/drivers/wifi`, 52 cases). `app/src/wifi_glue.c` is the thin
  `net_mgmt`/`wifi_mgmt` shell (scan + connect requests, event callbacks, IPv4
  capture), HW only — mirrors the nec.c (pure) under ir.c (HW) split.
- Scan: `NET_REQUEST_WIFI_SCAN` → `SCAN_RESULT`/`SCAN_DONE` feed the pure
  dedupe+sort; up to 24 APs (first-arrival cap, not strongest-N — fine because
  connect is by SSID and the page shows the top few). The result dump is paced
  (`k_msleep`) so the ESP32-S3 USB-Serial/JTAG TX ring buffer is not overwritten
  mid-burst. A periodic background scan (~15 s) keeps the list fresh and self-
  heals a scan stuck in SCANNING; it is suppressed once CONNECTED (scanning while
  associated drops frames).
- Connect + DHCP: `NET_REQUEST_WIFI_CONNECT` with the validated SSID/PSK →
  `CONNECT_RESULT`/`DISCONNECT_RESULT` drive the UI state; `NET_EVENT_IPV4_ADDR_ADD`
  captures the DHCP lease. Reconnect and DHCP have exactly one owner each: the
  ESP-IDF supplicant owns reconnect (the app FSM is a UI-state mirror that never
  drives retries), and `CONFIG_ESP32_WIFI_STA_AUTO_DHCPV4` owns DHCP (the glue
  never calls `net_dhcpv4_start`).
- Credentials: SSID/PSK come from `CONFIG_APP_WIFI_SSID` / `CONFIG_APP_WIFI_PSK`
  (default empty → scan-only). Real credentials live in a LOCAL, untracked overlay
  (`app/wifi-creds.local.conf`, gitignored); they are baked into the firmware for
  the demo but never committed, and only the SSID is ever logged.
- Demo: a PAGE_WIFI page shows the scan list (SSID + signal bars + security) and,
  once connected, the connection state and the DHCP IPv4 address.
- Status (2026-06-02): scan and connect+DHCP both runtime-verified on hardware
  (24 APs deduped/sorted; associated to a WPA2-PSK AP and obtained a DHCP lease).
  See TDD HW-014/HW-015.

## Build-helper and feature-status corrections (2026-12-04)

All build helpers must use the upstream StickS3 board and
`ZEPHYR_EXTRA_MODULES`, without setting a local board root. The Wi-Fi and demo
helpers must follow the default helper's board discovery.

Keep the existing PSRAM/Wi-Fi combination guard, describing it as unsupported
and unvalidated by this project rather than a proven silicon limitation.
Describe IR's current TX/RX path as LEDC plus GPIO edges; upstream RMT support
and its pending app integration are separate from that implementation.

## 5. Non-goals for v0.1

- Full ES8311 audio driver upstreaming.
- Full M5PM1 PMIC feature set (charger, fuel-gauge, GPIO expander, audio rails);
  v0.1 ships only the minimal LCD/L3B rail regulator.
- Deep sleep current optimization.
- Production-grade OTA.

## 6. Release phases

### v0.1 — public scaffold

- Project skeleton.
- Board-port starting point.
- Build scripts.
- SDD/TDD/ADR/backlog.

### v0.2 — build-verified board target

- `west build` succeeds for hello world or validation app.
- Known DTS/Kconfig limitations documented.

### v0.3 — hardware basic validation

- boot, console, buttons.

### v0.4 — display + IMU validation

- ST7789 display demo.
- BMI270 polling demo.

### v0.5 — upstream PR candidate

- cleaned board docs.
- small patchset against Zephyr upstream.

### v0.6 — comprehensive demo

- Modular multi-page demo app (P0).
- RGB565 text UI (P1) + live telemetry pages with button navigation (P2).
- Battery via M5PM1 MFD + ADC (P3, vendors upstream #109961).
- BLE manufacturer-data advertising + connectable GATT telemetry (P4, gated).
- ES8311 codec driver + I2S audio (P5, gated; also upstream task #21).
- Integration, polish, evidence (P6).

### v0.7 — IR (NEC) TX + RX

- IR transmit via the LEDC carrier (G46) + receive via GPIO edges (G42), gated
  `CONFIG_APP_IR`; NEC encode/decode unit-tested; TX→RX loopback self-test on HW.

### v0.8 — Wi-Fi station (scan + connect + DHCP)

- ESP32-S3 native Wi-Fi station, gated `CONFIG_APP_WIFI` (mutually exclusive with
  BLE); pure scan/connect/config logic unit-tested on native_sim; scan list +
  WPA2-PSK connect + DHCP lease runtime-verified on HW (HW-014/HW-015).
  Credentials kept local and untracked. Seeds an upstream follow-up that enables
  `&wifi` on the in-tree board.
