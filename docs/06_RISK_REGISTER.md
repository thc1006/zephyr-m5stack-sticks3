# Risk Register

## M5PM1 charger integration (2026-12-07)

The optional charger/status path is not board-verified. It preserves charge
settings at init and modifies only CHG_EN on an explicit control request.
CHG_STAT cannot establish full/discharging state, and PWR_SRC cannot establish
physical battery presence. Read errors remain unavailable values; write errors
require readback before retrying. Charging limits and external power direction
remain outside this feature. Hardware acceptance is deferred until a board is
available; see [the procedure](19_M5PM1_POWER_STATUS.md).

## RMT IR profile (2026-12-07)

The pulse_io profile compiles against a separate pinned Zephyr revision. Its
native tests cover pulse conversion; optical TX/RX, channel timing, IR supply
direction and amplifier inactivity need hardware evidence. A stop failure
disables the transport until reset so a possibly active buffer is not reused.
Do not combine this profile with the legacy codec or optional charger module.
See [the RMT procedure](20_IR_RMT.md); issue #9 remains open.

## Sleep and current baseline (2026-12-07)

The standalone diagnostic is build-verified only. No board is currently
available; timer/key wake and current reduction remain unmeasured. PM policy
notifications do not prove physical sleep. PMIC, rails, USB/debug and inherited
boot settings can dominate current. Quiet mode hides preparation errors, so
validate the corresponding verbose build first. Do not gate rails or close
issue #12 from these builds alone. See [the measurement gates](21_POWER_BASELINE.md).

## Grove integration (2026-12-04)

The optional scanner has no external-device hardware evidence yet (HW-035,
issue #11). Connector supply, external pull-ups and device voltage compatibility
must be established for that run; this feature makes no power-setting changes.
Address ACKs do not identify a device, and `-EIO` does not distinguish every
controller failure from an address NACK. The scanner stops on other controller
errors and keeps the error visible with any partial results. A dedicated thread
keeps transfers out of the UI and system workqueue. See
[the Grove procedure](18_GROVE_PORT_A.md).

| Risk | Impact | Probability | Mitigation |
|---|---:|---:|---|
| Board DTS does not compile on Zephyr 4.4 | High | Medium | Compare against current upstream boards before editing |
| LCD is ST7789P3, but Zephyr binding is ST7789V-oriented | Medium | Medium | Start with compatible driver, tune init properties empirically |
| ESP32-S3 USB/serial console configuration differs from skeleton | High | Medium | First milestone only targets boot + console using nearby ESP32-S3 boards |
| **Zephyr's ESP32 I2S driver leaks a mem-slab block on every START/DROP, and the app then HANGS** | High | **Certain (found on hardware, HW-019; root-caused and fixed at HW-021)** | `drivers/i2s/i2s_esp32.c`: `i2s_esp32_{rx,tx}_stop_transfer()` set `stream->data->mem_block` - the block the DMA is working on - to NULL **without returning it to the slab**, and `I2S_TRIGGER_DROP` calls exactly those. The queue purge that follows only frees what is in the message queue. So one block per direction is lost per cycle. It does not surface as an error: `i2s_buf_write()` allocates with `K_FOREVER` (`drivers/i2s/i2s_common.c`), so an exhausted slab is an **unkillable block with no log line**. Measured on silicon with `BLOCK_COUNT = 8`: free counts fell 8,7,6,5,4,3,2,1 across eight reconfigures and the ninth hung. **This hits our own audio app**: every capture session ends in a DROP, so opening the AUDIO page eight times and then a ninth would hang the device. Present in v4.4.0 **and on current main**. MITIGATION: `scripts/patch_zephyr_i2s_leak.sh`. **And the obvious fix is WRONG** - simply handing the block back CRASHES within two cycles (`FATAL EXCEPTION, EXCCAUSE 28`, `k_mem_slab_alloc` walking a free list whose next pointer is captured audio). The leak has been *masking* a use-after-free: the block was never returned, so the stray writes landed where nobody looked. **And the root cause is not in I2S at all - it is that `dma_stop()` is not a barrier** (see the row below). A canary measures it exactly - stamp the eight free RX blocks, hand them back, wait 50 ms, and **one comes back written to, every cycle**. The fix is therefore TWO independent patches: `scripts/patch_zephyr_dma_quiesce.sh` (reset the GDMA channel in `dma_esp32_stop()`) and `scripts/patch_zephyr_i2s_leak.sh` (return the block, stop the RX unit first, use `dma_stop()`'s return value, hand ownership of the block to the receive queue explicitly). Hardware-proved (HW-028): 100 cycles, 20 with TX deliberately starved, 35 ending in a graceful STOP or DRAIN and all 35 draining their tail block, slab flat at 8/8, canary 0 of 8 - repeated with 4096-byte blocks, which cross `I2S_ESP32_DMA_BUFFER_MAX_SIZE` and take the DMA's chunking path. `audio_slab_ok()` refuses to start a stream on an exhausted slab and names the fix, so an unpatched build gets a message instead of a mystery. **Reported and fixed upstream**: zephyr issue #113310, PR #113311 |
| **`dma_stop()` on ESP32 GDMA returns 0 while the channel is still writing into the caller's buffer** | High | **Certain (measured on hardware, HW-027)** | This is the root cause under the I2S row above, and it is **more general than I2S**: Zephyr's DMA API defines `dma_stop()` as "stops the DMA transfer and disables the channel", so **every ESP32 DMA client that frees or reuses a buffer after a successful `dma_stop()` has this exposure.** I2S is simply the one that got caught. `dma_esp32_stop()` writes `GDMA_INLINK_STOP_CHn` and returns. The TRM marks that bit **(R/W/SC)** - a self-clearing command **strobe with no acknowledge** - while `GDMA_INLINK_PARK_CHn` is **(RO)** *status*. "I asked" and "it happened" are different bits, and only the first was ever being written. **The obvious barrier does NOT work**: waiting on `INLINK_PARK` was measured over **890 stops and the FSM was ALREADY IDLE every single time** - it never spun once - and the DMA still wrote into the freed block (canary 1/8, crash at cycle 5). PARK observes "no more descriptors to fetch", not "no more bytes in flight"; ESP-IDF never polls it either (`gdma_ll_*_is_desc_fsm_idle()` has zero callers in that tree). MITIGATION: `scripts/patch_zephyr_dma_quiesce.sh` - **reset the channel** (`GDMA_IN_RST_CHn`: "RX FSM and RX FIFO **pointer**", which is exactly the state PARK cannot see; the TRM makes this reset step one of every START and describes no stop procedure at all). It costs a restarted transfer nothing, and that is documented rather than inferred: ESP-IDF's `gdma.h` says "Resetting a DMA channel won't break the connection with the target peripheral", and on **open** esp-idf issue **#18640** an Espressif engineer states "gdma_reset won't reset registers. It only reset the FIFO and FSM" - the exact scope this needs. **Ablation (HW-027): the reset ALONE, with the I2S unit left running and no peripheral-side stop at all, passes 100 cycles clean.** Reported upstream in zephyr issue #113310 / PR #113311 (commit 1 of 2). **Note the boundary: nobody at Espressif has said the channel keeps writing after `gdma_stop()`. That is our measurement, and it rests on the canary and the crash, not on a citation.** |
| M5PM1 has no upstream Zephyr driver | Medium | High | Treat as experimental; use M5PM1 docs/library as protocol source |
| ES8311 support is incomplete | Medium | High | **Resolved**: ES8311 playback (HW-006) + capture/mic + live meter (HW-016d/e) are HW-verified, native_sim 11/11. See the 2026-06 updates below; upstreaming is tracked by #7 |
| IR RX conflicts with speaker amplifier | Medium | Medium | Follow vendor warning: disable speaker amp before IR RX tests |
| Overclaiming “first” damages credibility | High | Medium | Use precise prior-art wording and keep evidence directory |
| Large automated edits drift from scope | Medium | Medium | Use `CONTRIBUTING.md`, small backlog stories, and `bash verify.sh` |

## Update 2026-05-30 (after hardware bring-up)

| Risk | Status | Notes / Mitigation |
|---|---|---|
| Board DTS does not compile on Zephyr 4.4 | **Resolved** | Rebuilt to HWMv2 (procpu/appcpu); `west build` succeeds; board discoverable |
| ESP32-S3 USB/serial console config differs | **Resolved** | `zephyr,console=&usb_serial`; boot/console runtime-verified (HW-001) |
| Chip stuck in DOWNLOAD mode on USB-Serial/JTAG | **Resolved** | RTS/hard reset does not re-sample GPIO0 strap on USJ; flash with `esptool --after watchdog-reset`. See `docs/10_HARDWARE_FLASHING_NOTES.md` |
| LCD x/y offsets for StickS3 ST7789P3 unknown | **Resolved** | x=52, y=40 from M5GFX source; verified on hardware (panel shows correct full-screen fills) |
| ST7789P3 vs `sitronix,st7789v` binding | **Resolved** | ST7789P3 works under `sitronix,st7789v` (same family); runtime-verified. Panel kept on CS0 (zephyr#100069) |
| M5PM1 gates LCD/peripheral power rail (no driver) | **Resolved** | L3B is a `regulator-fixed` switched via the M5PM1 MFD gpio child (PYG2); LCD lit (HW-003/010). The interim `m5stack,m5pm1-l3b-regulator` driver was superseded by the MFD path and removed |
| BMI270 INT routed via M5PM1 PMIC, not host GPIO | Open | No host `int-gpios`; polled IMU only until an M5PM1 driver exists |
| Octal PSRAM not enabled in v0.1 | **Resolved (#13)** | Now enabled via `overlay-psram.conf` (`CONFIG_ESP_SPIRAM`/`SPIRAM_MODE_OCT`, GPIO33–37), gated `CONFIG_APP_PSRAM` with a boot self-test (`app/src/psram.c`: external-heap alloc + R/W verify + `esp_ptr_external_ram` check). Build-verified (CI) AND **HW-verified on a real StickS3 (HW-018, `evidence/20260611-hw018-psram-selftest.log`)**: boot detects the 8 MB octal PSRAM (`Found 8MB PSRAM device`, 40 MHz) and the self-test reports `external R/W verified OK`; device stays alive. Default build stays PSRAM-free |

## Update 2026-06-01 (v0.6 comprehensive demo: M5PM1 MFD / BLE / audio)

| Risk | Status | Notes / Mitigation |
|---|---|---|
| BLE pulls a binary blob (Espressif controller HAL) | **Mitigated** | `CONFIG_BT`/`CONFIG_APP_BLE` are kept OUT of the default `prj.conf`; BLE lives behind `overlay-ble.conf`. The default build (and CI) is blob-free and green; the BLE build documents `west blobs fetch hal_espressif` |
| M5PM1 MFD init-priority / idle-sleep can leave L3B (LCD) dark | **Mitigated** | The L3B `regulator-fixed` enables via the MFD gpio child, so it must init after GPIO_M5PM1; `CONFIG_REGULATOR_FIXED_INIT_PRIORITY=83` gives I2C(50)<MFD(80)<ADC(81)<GPIO(82)<reg-fixed(83)<display(85). The MFD also clears idle-sleep (reg 0x09) and retries the first I2C transfer (local delta vs #109961). Covered by the MFD ztest + HW-010 |
| Audio amp safety (pops / leaving the speaker live) | **Mitigated** | AW8737 amp (PYG3) is off at rest and driven high only for the duration of a beep; the MFD gpio child uses a masked per-pin RMW so toggling PYG3 preserves the PYG2/L3B bit (LCD stayed lit when the amp toggled, HW-006) |
| BLE stops advertising after a connect/disconnect | **Resolved** | Inline `bt_le_adv_start()` in the disconnect callback returned `-EAGAIN` (connection context not yet freed) → device went silently non-discoverable. Fixed by restarting advertising from a `k_work`; re-scan saw fresh adverts after disconnect (HW-012) |

## Update 2026-06-01 (IR bring-up + M5PM1 telemetry finding)

| Risk | Status | Notes / Mitigation |
|---|---|---|
| M5PM1 cannot measure battery current / SoC on-device | **Accepted (hardware limit)** | The M5PM1 register map exposes voltages only (VBAT/VIN/5VINOUT/VREF + temperature + 2 GPIO analog); there is no current, coulomb-counter or SoC register (verified vs the official `m5stack/M5PM1` lib, the datasheet, PR #109961, and Espressif's StickS3 driver). The on-device current + per-state dataset (issue #4) is not achievable; reframed to an external-USB-meter table (coarse) or a host-side VBAT→SoC estimate. RFC #1 reframed accordingly |
| Zephyr 4.4 has no ESP32 RMT driver for IR | **Mitigated** | IR uses stock drivers instead: LEDC PWM carrier (TX, G46) + MCPWM input capture (RX, G42). A proper ESP32 RMT driver is a separate upstream opportunity, not a blocker here |
| IR NEC envelope jitter under Wi-Fi/BT load | **Open (mitigated by design)** | The carrier is HW-generated by LEDC; only the ~560 µs envelope is software-timed (`k_busy_wait` + per-frame IRQ mask) and NEC tolerates ~±20%. Fallback: drive the envelope from a counter alarm (timer0/1) if marginal. Validate on HW (HW-005) |
| IR RX assumes G42 is a demodulated receiver (envelope, not raw 38 kHz) | **Open** | If MCPWM capture shows the 38 kHz carrier rather than the NEC envelope, the RX decode approach must be revisited. Confirm early on hardware |
| IR receive vs speaker amp | **Mitigated** | The AW8737 amp is off at rest (only high during a beep); the rule for RX is "do not beep while capturing" - no audio-gating change needed |
| IR RX only decodes NEC, not other remote protocols | **Accepted (scope)** | The G42 receiver works (a real remote produced ~10k edges in 40 s) and NEC is decoded (on-device loopback). Other protocols (RC5/RC6/SIRC/...) are not decoded - Zephyr has no IR subsystem to host protocol decoders, so adding them is out of scope; non-NEC remotes still register on the "IR act" counter. A proper ESP32 RMT driver + an IR decoder framework would be a separate, larger upstream effort |

## Update 2026-06-02 (Wi-Fi station: scan + connect + DHCP)

| Risk | Status | Notes / Mitigation |
|---|---|---|
| Wi-Fi + BLE assumed to coexist | **Mitigated** | Not a validated Zephyr config; enforced three ways: `APP_WIFI depends on !APP_BLE`, `overlay-wifi.conf` forces `CONFIG_APP_BLE=n`, and a `BUILD_ASSERT(!(IS_ENABLED(CONFIG_WIFI) && IS_ENABLED(CONFIG_BT)))` in main.c. One radio at a time |
| Cannot connect to a WPA3-only AP | **Accepted (build limit)** | WPA2-PSK only: `CONFIG_ESP32_WIFI_ENABLE_WPA3_SAE` pulls an ECC/PSA path that does not build against this workspace's tf-psa-crypto. WPA2 connect is HW-verified (HW-015); WPA3 is a future enhancement |
| Reconnect driven by two owners (FSM + supplicant) | **Resolved** | The bundled ESP-IDF supplicant owns reconnect; the app `wifi_fsm` is a UI-state mirror that never drives retries (`wifi_fsm_should_retry`/backoff exercised only by native_sim). The glue never drives the failure-count path, so the mirror cannot latch a terminal FAILED while the supplicant keeps retrying |
| DHCP started twice | **Resolved** | `CONFIG_ESP32_WIFI_STA_AUTO_DHCPV4=y` is the single DHCP owner; the glue only reads the lease via `NET_EVENT_IPV4_ADDR_ADD` and never calls `net_dhcpv4_start` |
| Scan list incomplete in a dense RF environment | **Accepted (display limit)** | The scan keeps the first 24 APs (first-arrival cap, not strongest-N); fine because connect is by SSID (never from this list) and the page shows the top few after the RSSI sort |
| Scanning while associated disrupts the link | **Mitigated** | The periodic background scan is suppressed once CONNECTED; only an explicit page-entry scan can run while associated |
| Scan stuck in SCANNING (request accepted, no SCAN_DONE) | **Mitigated** | A scan in SCANNING past a timeout is treated as lost and re-issued, so the device keeps scanning instead of freezing. The related v3.7-branch driver latch (a failed scan that never clears `scan_cb`, so all later scans return `-EINPROGRESS` — issue #110290) does NOT affect us: v4.4's `esp32_wifi_scan` clears `scan_cb` on every failure path (PR #106329) |
| Wi-Fi credentials committed by accident | **Mitigated** | SSID/PSK default empty in committed Kconfig (clean checkout = scan-only); real values live only in the gitignored `app/wifi-creds.local.conf` (`*.local.conf`, `.config`, `*.config`, `twister-out*/` all ignored). Only the SSID is logged, never the PSK; no secret is in any tracked file or git history |
| SPIRAM breaks Wi-Fi (R8 silicon) | **Mitigated** | `CONFIG_ESP_SPIRAM` left off for the Wi-Fi build (system heap); scan + connect verified working without it (the conflict is the documented upstream issue zephyrproject-rtos/zephyr#74246). The two are now hard-mutually-exclusive: `CONFIG_APP_PSRAM` depends on `!APP_WIFI`, and a `BUILD_ASSERT(!(CONFIG_ESP_SPIRAM && CONFIG_WIFI))` in `main.c` blocks the raw combination (#13) |

## Update 2026-06-05 (audio capture / microphone, HW-016)

| Risk | Status | Notes / Mitigation |
|---|---|---|
| ES8311 ADC capture brought up blind (reference-derived regs, first silicon test) | **Resolved (HW-016d, 2026-06-06)** | The reference-derived ADC regs were correct all along. HW-016d: a live mic capture (full-duplex, amp OFF, no beep) plus a loud external clap drove RMS from ~0-6 (quiet) to 12,000-30,000 with peak at full-scale 32767, so the on-board analog mic → ES8311 ADC → I2S0 RX → DSP chain is verified end to end. The earlier `0x44 = 0x08` rms=0 was a WEAK-ACOUSTIC-STIMULUS confound, not a fault: the on-board 440 Hz beep is too quiet to couple to the adjacent mic, every ADC reg reads back exactly as written, and the `0x44 = 0x68` digital-mux loopback had already verified ASDOUT + I2S0 RX + DSP. #6 RESOLVED; PAGE_AUDIO is now a live mic meter. Evidence: `evidence/20260606-hw016d-mic-works.log` + the live-meter log/photo |
| Inline per-render full-duplex capture corrupts the SPI display + wedges I2S | **Resolved (HW-016e, capture thread)** | Running the mic capture in the UI render path (per tick) made the very next SPI display write fail (the AUDIO body rendered all black) and, over time, wedged I2S (device frozen, no serial). Fixed by a dedicated capture thread that streams ONE continuous full-duplex session while the AUDIO page is up and only publishes the level; the UI reads it and never touches I2S. Capture is gated to the page (one START / one DROP) and enabled only after the page is painted, so the AUDIO entry paint is not concurrent with the I2S session start. HW-verified: live bar, clean header, device responsive (no freeze observed in testing) |

## Update 2026-07-13 (ES8311 analog settling, HW-023)

| Risk | Status | Notes / Mitigation |
|---|---|---|
| **Capture reads a zero noise floor for ~6 s after a `0x00` reset or an analog-supply cut — but NOT after a cold power-on, and nobody knows why** | **Open — mechanism NOT established; the driver avoids causing it** | Three things were measured, and they do not fit the obvious story. (a) After the `0x00` block reset, the ADC's noise floor is **exactly zero for ~6.2 s**, then normal forever. (b) After **cutting the L3B rail (M5PM1 PYG2) — which this app's own LCD power control does** — the same deafness, with no reset involved at all. (c) After a **genuine cold power-on** (physically unplugged and replugged), **the ADC is ALIVE at the earliest measurable moment (t=2.2 s)**, with an elevated floor that decays to baseline by ~7 s. At the *same* t=2.2 s after a reset, the floor is 0. **So the reset is not "a cold start, brought forward" — it puts the part somewhere a cold start never goes.** The tidy explanation (three 1 µF reference caps discharging and recharging) is **refuted by (c)**: a cold boot charges those same caps from zero and does not go deaf. What (a) and (b) share and (c) does not is that they are *partial* power-downs. That is a hypothesis, not a finding. **Consequence for the driver:** it never resets the codec (a known register state is reached by writing the registers, at zero cost — measured), so it never causes this. **Consequence for consumers: anything that drops L3B must not trust the microphone for ~6 s afterwards.** Playback appears unaffected, though no test here separates a deaf mic from a dead speaker. VMIDSEL's documented fast-charge mode was tried and was inconclusive (HW-025). Evidence: `evidence/20260712-hw023-es8311-reset-is-innocent-adc-needs-6s.log`, `evidence/20260713-hw026-es8311-cold-boot-is-not-deaf.log` |
| **A test that measures the codec while it is still settling will read the settling as a frequency response** | **Resolved in the instrument (HW-023)** | This is not hypothetical: it is how "the software reset deafens the ADC below ~22 kHz" was manufactured, and it stood as a documented finding — in the driver, the binding and an upstream PR — until the rate table was reversed. The sweep's rate order ascends, and so does time, so the two are collinear. The sweep's header comment, its baseline comment and the banner it prints **into every evidence log it produces** now all say so. **Do not read a low-rate cliff off that sweep without reversing the table first.** |
