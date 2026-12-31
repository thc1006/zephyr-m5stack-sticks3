/* SPDX-License-Identifier: Apache-2.0 */
#include <stdlib.h>

#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/input/input.h>
#include <zephyr/dt-bindings/input/input-event-codes.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/printk.h>

#include "pages.h"
#include "status.h"
#include "ui.h"
#ifdef CONFIG_APP_BLE
#include "ble.h"
#endif
#ifdef CONFIG_APP_AUDIO
#include "audio.h"
#endif
#ifdef CONFIG_APP_IR
#include "ir.h"
#endif
#ifdef CONFIG_APP_WIFI
#include "wifi_glue.h"
#endif
#ifdef CONFIG_APP_PSRAM
#include "psram.h"
#endif
#ifdef CONFIG_APP_GROVE
#include "grove.h"
#endif

/*
 * Wi-Fi and BLE share the ESP32-S3 radio and their coexistence is not a
 * validated Zephyr configuration, so the two stacks must never be compiled
 * together. CONFIG_APP_WIFI depends on !CONFIG_APP_BLE, but the stack Kconfigs
 * are set directly by the overlays, so guard at the stack level too.
 */
BUILD_ASSERT(!(IS_ENABLED(CONFIG_WIFI) && IS_ENABLED(CONFIG_BT)),
	     "Wi-Fi and BLE coexistence is not validated on ESP32-S3; build with "
	     "overlay-wifi.conf OR overlay-ble.conf, not both.");

/*
 * This project has not validated octal PSRAM together with Wi-Fi. Keep that
 * unsupported combination disabled, as documented by CONFIG_APP_PSRAM. The
 * stack Kconfigs also come from overlays, so guard at the stack level too.
 */
BUILD_ASSERT(!(IS_ENABLED(CONFIG_ESP_SPIRAM) && IS_ENABLED(CONFIG_WIFI)),
	     "Octal PSRAM with Wi-Fi is unsupported by this project; build with "
	     "overlay-psram.conf OR overlay-wifi.conf, not both.");

#define LOOP_MS 1000

#ifdef CONFIG_APP_WIFI
/*
 * Wi-Fi background-scan cadence (ms): the first scan a few seconds after boot,
 * then periodically. A scan stuck in SCANNING past WIFI_SCAN_STUCK_MS is treated
 * as lost so the device keeps scanning instead of freezing.
 */
#define WIFI_SCAN_FIRST_MS  3000
#define WIFI_SCAN_PERIOD_MS 15000
#define WIFI_SCAN_STUCK_MS  30000
#define WIFI_CONNECT_AT_MS  5000 /* auto-connect this long after boot */
#endif

/* KEY1 = G11, KEY2 = G12 (hardware-confirmed; active-low, pull-up). */
#define KEY1_PIN 11
#define KEY2_PIN 12

atomic_t app_current_page = ATOMIC_INIT(PAGE_HOME);

/* Given by the input callback so the main loop re-renders immediately on a
 * button press instead of waiting out its periodic tick.
 */
K_SEM_DEFINE(nav_sem, 0, 1);

void app_page_next(void)
{
	atomic_val_t v = atomic_get(&app_current_page);

	atomic_set(&app_current_page, (v + 1) % PAGE_COUNT);
}

void app_page_prev(void)
{
	atomic_val_t v = atomic_get(&app_current_page);

	atomic_set(&app_current_page, (v + PAGE_COUNT - 1) % PAGE_COUNT);
}

#ifdef CONFIG_APP_AUDIO
/*
 * PAGE_AUDIO_REC modal state machine (issue #14). While on the REC page the two
 * buttons drive record/play/re-record/exit instead of page nav; every other
 * page is unchanged. K1 short = record (IDLE) / play (REVIEW) / stop (RECORDING);
 * K1 long (held) in REVIEW = re-record; K2 = exit to the next page.
 */
#define REC_LONGPRESS_MS 1000

static void rec_page_k1(bool long_press)
{
	switch (audio_rec_get_state()) {
	case AUDIO_REC_IDLE:
		audio_record_request();
		break;
	case AUDIO_REC_REVIEW:
		if (long_press) {
			audio_record_request(); /* hold = re-record */
		} else {
			audio_play_request();   /* tap = play */
		}
		break;
	case AUDIO_REC_RECORDING:
		audio_record_stop_request(); /* tap = stop early */
		break;
	default: /* PLAYING: ignore input */
		break;
	}
	k_sem_give(&nav_sem);
	printk("REC-PAGE K1 %s\n", long_press ? "long" : "short");
}

static void rec_page_k2(void)
{
	enum audio_rec_state s = audio_rec_get_state();

	if (s == AUDIO_REC_RECORDING || s == AUDIO_REC_PLAYING) {
		/*
		 * Don't leave mid-recording, and don't leave mid-playback: the
		 * audio thread still owns I2S/codec, so painting another page's
		 * first frame concurrently can wedge I2S (HW-016e). Per the #14
		 * button map, K2 is inert in both states.
		 */
		return;
	}
	app_page_next(); /* exit -> next page */
	k_sem_give(&nav_sem);
}
#endif /* CONFIG_APP_AUDIO */

/*
 * gpio-keys reports KEY1/KEY2 via the input subsystem. On most pages the
 * callback only advances the atomic page index (KEY1 next, KEY2 prev) on press.
 * On PAGE_AUDIO_REC it is modal (see above): K1 is decided on RELEASE so a short
 * vs long press can be told apart, and K2 exits on press. All drawing happens in
 * the main loop.
 */
static void input_cb(struct input_event *evt, void *user_data)
{
	ARG_UNUSED(user_data);

	if (evt->type != INPUT_EV_KEY) {
		return;
	}

#ifdef CONFIG_APP_AUDIO
	if (app_page_get() == PAGE_AUDIO_REC) {
		/* k1_armed guards against the RELEASE of the very press that
		 * navigated INTO this page firing a spurious action (that press
		 * was handled below as page-nav, so it never armed K1 here).
		 */
		static int64_t k1_down_ms;
		static bool k1_armed;

		if (evt->code == INPUT_KEY_0) {
			if (evt->value != 0) {
				k1_down_ms = k_uptime_get();
				k1_armed = true;
			} else if (k1_armed) {
				k1_armed = false;
				rec_page_k1((k_uptime_get() - k1_down_ms) >=
					    REC_LONGPRESS_MS);
			}
		} else if (evt->code == INPUT_KEY_1 && evt->value != 0) {
			rec_page_k2();
			/* If K2 exited the page mid-K1-hold, disarm K1: otherwise
			 * the (ignored) release lands off-page and k1_armed stays
			 * set, so the release of the press that later navigates
			 * back in would fire a spurious REC action.
			 */
			if (app_page_get() != PAGE_AUDIO_REC) {
				k1_armed = false;
			}
		}
		return;
	}
#endif

	if (evt->value == 0) {
		return; /* page nav is press-only */
	}

	if (evt->code == INPUT_KEY_0) {
		app_page_next();
	} else if (evt->code == INPUT_KEY_1) {
		app_page_prev();
	} else {
		return;
	}

	k_sem_give(&nav_sem); /* wake the loop -> instant redraw */
	printk("BUTTON code=%u -> page=%ld\n", evt->code,
	       (long)atomic_get(&app_current_page));
}
INPUT_CALLBACK_DEFINE(NULL, input_cb, NULL);

static const char *sensor_subunit_sign(const struct sensor_value *value)
{
	return value->val1 == 0 && value->val2 < 0 ? "-" : "";
}

int main(void)
{
	printk("M5StickS3 Zephyr validation app\n");
	printk("Board: %s\n", CONFIG_BOARD);

#ifdef CONFIG_APP_PSRAM
	/* Run the PSRAM self-test early, before the UI/feature inits below start
	 * their worker threads. Allocating from the external shared-multi-heap is
	 * reliable during init, but an older Zephyr showed a multi-threaded hang
	 * when allocating from the main loop with threads running (upstream
	 * zephyr#98137); keeping it in the least-threaded window matches the
	 * upstream spiram_test sample and avoids that exposure.
	 */
	/*
	 * The result used to be discarded. A failing PSRAM then produced a device
	 * that booted, drew its UI and reported itself alive, with one LOG_ERR
	 * buried in the stream: exactly the shape of a false pass, for a human and
	 * for a log parser alike. This is validation firmware, so say it loudly and
	 * say it in a form that is greppable.
	 */
	if (!psram_selftest()) {
		printk("\n"
		       "*** PSRAM SELF-TEST FAILED ***\n"
		       "*** This image is NOT validated. A normal-looking boot is not a "
		       "pass. ***\n\n");
	}
#endif

	const struct device *g0 = DEVICE_DT_GET(DT_NODELABEL(gpio0));

	status_init();
	ui_init();
#ifdef CONFIG_APP_AUDIO
	(void)audio_init();
#ifdef CONFIG_APP_AUDIO_RATE_SWEEP
	/*
	 * Driver validation, before any page can claim the codec. Blocks for a few
	 * seconds and restores the app's own audio configuration when it returns.
	 *
	 * The banner is the machine-readable result. Without it the only record of a
	 * failed rate is one line in the middle of the sweep's own output, and the UI
	 * comes up and reports the device alive either way, so a log parser -- or a
	 * person skimming -- would see a healthy boot and miss it.
	 */
	if (audio_rate_sweep() < 0) {
		printk("*** ES8311 CLOCK/ROUTE/CAPTURE SWEEP FAILED ***\n");
	} else {
		printk("*** ES8311 CLOCK/ROUTE/CAPTURE SWEEP PASSED ***\n");
	}
#endif
#ifdef CONFIG_APP_I2S_STRESS
	/*
	 * The I2S mem-slab leak, made visible, and the tx_disable path the fix for it
	 * has to be safe on. Same banner discipline as the sweep: the verdict is a line
	 * a log parser can act on, because the UI comes up and reports the device alive
	 * either way.
	 */
	if (audio_i2s_stress() < 0) {
		printk("*** I2S SLAB STRESS FAILED ***\n");
	} else {
		printk("*** I2S SLAB STRESS PASSED ***\n");
	}
#endif
#endif
#ifdef CONFIG_APP_BLE
	(void)ble_init();
#endif
#ifdef CONFIG_APP_IR
	(void)ir_init();
#endif
#ifdef CONFIG_APP_WIFI
	(void)wifi_glue_init();
#endif

	while (1) {
		struct app_status st;
		enum app_page page = app_page_get();

#ifdef CONFIG_APP_AUDIO
		/*
		 * The live mic meter (folded into the REC page's READY/REVIEW screens)
		 * runs the capture thread. Run it only while on the REC page and NOT
		 * actively recording/playing (those own I2S instead). Stop it BEFORE
		 * painting any other context and (re)start AFTER painting, so a page's
		 * first paint is never concurrent with the I2S session start/stop
		 * (HW-016e). The thread services a record/play request ahead of the
		 * meter, so pressing K1 breaks out of metering cleanly.
		 */
		/* Snapshot the state once: the audio thread can transition it
		 * between reads, so two getter calls could disagree and yield a
		 * torn meter decision.
		 */
		enum audio_rec_state rec_st = audio_rec_get_state();
		bool meter = (page == PAGE_AUDIO_REC) &&
			     (rec_st == AUDIO_REC_IDLE ||
			      rec_st == AUDIO_REC_REVIEW);

		if (!meter) {
			audio_capture_set(false);
		}
#endif

#ifdef CONFIG_APP_GROVE
		{
			static enum app_page grove_prev = PAGE_COUNT;

			if (page == PAGE_GROVE && page != grove_prev) {
				(void)grove_scan_start();
			}
			grove_prev = page;
		}
#endif
		status_sample(&st);
		ui_render(page, &st);

#ifdef CONFIG_APP_AUDIO
		if (meter) {
			audio_capture_set(true);
		}
#endif
#ifdef CONFIG_APP_BLE
		ble_update(&st);
#endif
#ifdef CONFIG_APP_IR
		/*
		 * Transmit a test NEC frame once on ENTERING the IR page (a loopback
		 * blink, phone-camera visible). Stay quiet afterwards so RX can
		 * receive an external remote cleanly, without TX self-interference.
		 */
		{
			static enum app_page ir_prev = PAGE_COUNT;

			if (page == PAGE_IR && page != ir_prev && ir_ready()) {
				ir_tx_test();
			}
			ir_prev = page;
		}
		{
			static uint32_t ir_rx_seen;
			uint32_t n = ir_rx_count();

			if (n != ir_rx_seen) {
				uint8_t a = 0;
				uint8_t c = 0;

				ir_rx_seen = n;
				(void)ir_rx_last(&a, &c);
				printk("IR RX addr=0x%02x cmd=0x%02x (#%u)\n", a, c,
				       (unsigned int)n);
			}
		}
#endif
#ifdef CONFIG_APP_WIFI
		/*
		 * Start a scan on ENTERING the Wi-Fi page, and otherwise every ~15 s
		 * (first at ~3 s after boot, then periodically) so the AP list stays
		 * fresh and a scan is always present on the serial log. Results arrive
		 * asynchronously and are logged by the glue.
		 */
		{
			static enum app_page wifi_prev = PAGE_COUNT;
			static int64_t wifi_last_scan;
			static bool wifi_conn_tried;

			/*
			 * Auto-connect once, a few seconds after boot, when an SSID is
			 * configured (from the local, untracked credentials overlay). With
			 * no SSID the literal is empty at compile time and this is skipped,
			 * so the default build only scans.
			 */
			if (!wifi_conn_tried && sizeof(CONFIG_APP_WIFI_SSID) > 1 &&
			    st.uptime_ms > WIFI_CONNECT_AT_MS) {
				enum wifi_sec sec = (sizeof(CONFIG_APP_WIFI_PSK) > 1)
							    ? WIFI_SEC_PSK
							    : WIFI_SEC_NONE;

				wifi_conn_tried = true;
				(void)wifi_glue_connect(CONFIG_APP_WIFI_SSID,
							CONFIG_APP_WIFI_PSK, sec);
			}

			if (page == PAGE_WIFI && page != wifi_prev) {
				if (wifi_glue_scan_start() == 0) {
					wifi_last_scan = st.uptime_ms;
				}
			} else if (st.uptime_ms > WIFI_SCAN_FIRST_MS &&
				   wifi_glue_conn_state() != M5WIFI_STATE_CONNECTED &&
				   (wifi_last_scan == 0 ||
				    st.uptime_ms - wifi_last_scan > WIFI_SCAN_PERIOD_MS)) {
				/*
				 * A scan in flight normally blocks a new one, but a scan stuck
				 * in SCANNING past WIFI_SCAN_STUCK_MS is treated as lost (the
				 * esp32 driver can accept the request yet never emit SCAN_DONE
				 * under OOM/RF-busy) so scanning resumes instead of freezing.
				 * Background scanning stops once CONNECTED (scanning while
				 * associated drops frames).
				 */
				bool busy = wifi_glue_state() == WIFI_GLUE_SCANNING;
				int64_t age = st.uptime_ms - wifi_last_scan;

				if (!busy || age > WIFI_SCAN_STUCK_MS) {
					if (wifi_glue_scan_start() == 0) {
						wifi_last_scan = st.uptime_ms;
					}
				}
			}
			wifi_prev = page;
		}
#endif

		int k1 = device_is_ready(g0) ? gpio_pin_get_raw(g0, KEY1_PIN) : -1;
		int k2 = device_is_ready(g0) ? gpio_pin_get_raw(g0, KEY2_PIN) : -1;

		printk("alive uptime_ms=%lld page=%d KEY1=%d KEY2=%d bat=%d soc=%d "
		       "vin=%d imu=%d accel=[%s%d.%06d %s%d.%06d %s%d.%06d]\n",
		       st.uptime_ms, page, k1, k2, st.bat_mv, st.soc_pct, st.vin_mv,
		       st.imu_ok, sensor_subunit_sign(&st.accel[0]),
		       st.accel[0].val1, abs(st.accel[0].val2),
		       sensor_subunit_sign(&st.accel[1]),
		       st.accel[1].val1, abs(st.accel[1].val2),
		       sensor_subunit_sign(&st.accel[2]),
		       st.accel[2].val1, abs(st.accel[2].val2));

#ifdef CONFIG_APP_POWER_STATUS
		printk("power source_mask=%d charge_status=%d CHG_EN=%d\n",
		       st.power_sources, st.charge_status, st.charge_enabled);
#endif
		/*
		 * Wake early on a button press; otherwise tick every LOOP_MS, but
		 * faster on the AUDIO page so the live mic meter updates smoothly.
		 */
		uint32_t tick_ms = LOOP_MS;
#ifdef CONFIG_APP_AUDIO
		if (page == PAGE_AUDIO_REC) {
			tick_ms = 250; /* live meter / record countdown + state */
		}
#endif
		k_sem_take(&nav_sem, K_MSEC(tick_ms));
	}

	return 0;
}
