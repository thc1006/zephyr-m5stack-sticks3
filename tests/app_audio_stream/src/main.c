/*
 * Copyright (c) 2026 Hsiu-Chi Tsai
 * SPDX-License-Identifier: Apache-2.0
 */

#include <zephyr/ztest.h>
#include <zephyr/drivers/emul.h>
#include <zephyr/drivers/i2c.h>

#include "audio_stream.h"
#include "emul_es8311.h"

#define CODEC_NODE DT_NODELABEL(codec)
#define DAC_MUTE 0x31
#define DAC_MUTE_BITS 0x60
#define SDP_OUT 0x0A
#define SDP_MUTE BIT(6)

static const struct device *const codec = DEVICE_DT_GET(CODEC_NODE);
static const struct i2c_dt_spec bus = I2C_DT_SPEC_GET(CODEC_NODE);
static const struct emul *const emul = EMUL_DT_GET(CODEC_NODE);
static bool tx_running;
static bool rx_running;
static int start_error;
static int drop_error;
static struct {
	enum i2s_dir dir;
	enum i2s_trigger_cmd cmd;
	uint8_t input;
	uint8_t output;
} events[4];
static size_t event_count;

static uint8_t reg_get(uint8_t reg)
{
	uint8_t value;

	zassert_ok(i2c_reg_read_byte_dt(&bus, reg, &value));
	return value;
}

static int fake_trigger(const struct device *dev, enum i2s_dir dir,
			enum i2s_trigger_cmd cmd)
{
	int ret = cmd == I2S_TRIGGER_START ? start_error : drop_error;
	bool running = cmd == I2S_TRIGGER_START;

	ARG_UNUSED(dev);
	zassert_true(cmd == I2S_TRIGGER_START || cmd == I2S_TRIGGER_DROP);
	zassert_true(event_count < ARRAY_SIZE(events));
	events[event_count].dir = dir;
	events[event_count].cmd = cmd;
	events[event_count].input = reg_get(SDP_OUT);
	events[event_count].output = reg_get(DAC_MUTE);
	event_count++;
	if (ret == 0) {
		/* I2S directions are enum selectors, not bit masks. */
		if (dir == I2S_DIR_TX || dir == I2S_DIR_BOTH) {
			tx_running = running;
		}
		if (dir == I2S_DIR_RX || dir == I2S_DIR_BOTH) {
			rx_running = running;
		}
	}
	return ret;
}

static DEVICE_API(i2s, fake_api) = {
	.trigger = fake_trigger,
};

DEVICE_DEFINE(test_i2s, "test_i2s", NULL, NULL, NULL, NULL, POST_KERNEL,
	      CONFIG_KERNEL_INIT_PRIORITY_DEVICE, &fake_api);

static const struct device *const transport = DEVICE_GET(test_i2s);

static void before(void *fixture)
{
	struct audio_codec_cfg cfg = {
		.mclk_freq = 16000U * 256U,
		.dai_type = AUDIO_DAI_TYPE_I2S,
		.dai_route = AUDIO_ROUTE_PLAYBACK_CAPTURE,
		.dai_cfg.i2s = {
			.word_size = 16,
			.channels = 2,
			.frame_clk_freq = 16000,
			.options = I2S_OPT_BIT_CLK_TARGET | I2S_OPT_FRAME_CLK_TARGET,
		},
	};

	ARG_UNUSED(fixture);
	emul_es8311_reset(emul);
	zassert_true(device_is_ready(codec));
	zassert_ok(audio_codec_configure(codec, &cfg));
	tx_running = false;
	rx_running = false;
	start_error = 0;
	drop_error = 0;
	event_count = 0;
}

ZTEST(audio_stream, test_legacy_output_leaves_capture_muted)
{
	audio_codec_start_output(codec);
	zassert_ok(i2s_trigger(transport, I2S_DIR_BOTH, I2S_TRIGGER_START));
	zassert_false(reg_get(DAC_MUTE) & DAC_MUTE_BITS);
	zassert_true(reg_get(SDP_OUT) & SDP_MUTE);
}

ZTEST(audio_stream, test_capture_orders_clocks_and_mute)
{
	zassert_ok(audio_stream_start(transport, I2S_DIR_BOTH, codec, AUDIO_DAI_DIR_RX));
	zassert_true(events[0].input & SDP_MUTE, "RX unmuted before clocks started");
	zassert_false(reg_get(SDP_OUT) & SDP_MUTE);
	zassert_equal(reg_get(DAC_MUTE) & DAC_MUTE_BITS, DAC_MUTE_BITS,
		      "clock carrier must not unmute the DAC");
	zassert_true(tx_running && rx_running);
	zassert_ok(audio_stream_stop(transport, I2S_DIR_BOTH, codec, AUDIO_DAI_DIR_RX));
	zassert_true(events[1].input & SDP_MUTE, "clocks dropped before RX mute");
	zassert_equal(events[1].cmd, I2S_TRIGGER_DROP);
	zassert_false(tx_running || rx_running);
}

ZTEST(audio_stream, test_playback_stop_preserves_capture)
{
	rx_running = true;
	zassert_ok(audio_codec_start(codec, AUDIO_DAI_DIR_RX));
	zassert_ok(audio_stream_start(transport, I2S_DIR_TX, codec, AUDIO_DAI_DIR_TX));
	zassert_ok(audio_stream_stop(transport, I2S_DIR_TX, codec, AUDIO_DAI_DIR_TX));
	zassert_true(rx_running);
	zassert_false(tx_running);
	zassert_false(reg_get(SDP_OUT) & SDP_MUTE);
	zassert_equal(events[1].output & DAC_MUTE_BITS, DAC_MUTE_BITS);
}

ZTEST(audio_stream, test_i2s_start_failure_preserves_other_direction)
{
	tx_running = true;
	zassert_ok(audio_codec_start(codec, AUDIO_DAI_DIR_TX));
	start_error = -EIO;
	zassert_equal(audio_stream_start(transport, I2S_DIR_RX, codec, AUDIO_DAI_DIR_RX), -EIO);
	zassert_true(tx_running);
	zassert_false(rx_running);
	zassert_false(reg_get(DAC_MUTE) & DAC_MUTE_BITS);
	zassert_true(events[1].input & SDP_MUTE);
	zassert_equal(events[1].dir, I2S_DIR_RX);
}

ZTEST(audio_stream, test_codec_start_failure_drops_clocks)
{
	emul_es8311_fail_write_to(emul, 0x17); /* RX volume before first unmute. */
	zassert_equal(audio_stream_start(transport, I2S_DIR_BOTH, codec, AUDIO_DAI_DIR_RX), -EIO);
	zassert_true(events[1].input & SDP_MUTE);
	zassert_equal(events[1].output & DAC_MUTE_BITS, DAC_MUTE_BITS);
	zassert_false(tx_running || rx_running);
}

ZTEST(audio_stream, test_tx_start_failure_rolls_back_started_rx)
{
	emul_es8311_fail_write_to(emul, 0x32); /* TX volume, after RX start succeeded. */
	zassert_equal(audio_stream_start(transport, I2S_DIR_BOTH, codec, AUDIO_DAI_DIR_TXRX),
		      -EIO);
	zassert_true(events[1].input & SDP_MUTE);
	zassert_equal(events[1].output & DAC_MUTE_BITS, DAC_MUTE_BITS);
	zassert_false(tx_running || rx_running);
}

ZTEST(audio_stream, test_failed_mute_is_reported_and_drop_attempted)
{
	zassert_ok(audio_stream_start(transport, I2S_DIR_BOTH, codec, AUDIO_DAI_DIR_RX));
	emul_es8311_fail_write_to(emul, SDP_OUT);
	zassert_equal(audio_stream_stop(transport, I2S_DIR_BOTH, codec, AUDIO_DAI_DIR_RX), -EIO);
	zassert_false(tx_running || rx_running);
	zassert_false(events[1].input & SDP_MUTE, "I2C failure cannot guarantee mute");
}

ZTEST(audio_stream, test_drop_error_is_reported)
{
	zassert_ok(audio_stream_start(transport, I2S_DIR_BOTH, codec, AUDIO_DAI_DIR_RX));
	drop_error = -ETIMEDOUT;
	zassert_equal(audio_stream_stop(transport, I2S_DIR_BOTH, codec, AUDIO_DAI_DIR_RX),
		      -ETIMEDOUT);
	zassert_true(events[1].input & SDP_MUTE);
	zassert_true(tx_running && rx_running);
}

ZTEST_SUITE(audio_stream, NULL, NULL, before, NULL, NULL);
