/*
 * Copyright (c) 2026 Hsiu-Chi Tsai
 * SPDX-License-Identifier: Apache-2.0
 */

#include "audio_stream.h"

#include <zephyr/logging/log.h>

LOG_MODULE_REGISTER(audio_stream, LOG_LEVEL_INF);

int audio_stream_stop(const struct device *i2s, enum i2s_dir transport_dir,
		      const struct device *codec, audio_dai_dir_t codec_dir)
{
	int codec_ret = audio_codec_stop(codec, codec_dir);
	int transport_ret = i2s_trigger(i2s, transport_dir, I2S_TRIGGER_DROP);

	/* Attempt DROP even if an I2C failure prevents confirming the mute. */
	return codec_ret < 0 ? codec_ret : transport_ret;
}

int audio_stream_start(const struct device *i2s, enum i2s_dir transport_dir,
		       const struct device *codec, audio_dai_dir_t codec_dir)
{
	int ret = i2s_trigger(i2s, transport_dir, I2S_TRIGGER_START);

	if (ret == 0) {
		ret = audio_codec_start(codec, codec_dir);
	}
	if (ret < 0) {
		int cleanup_ret = audio_stream_stop(i2s, transport_dir, codec, codec_dir);

		if (cleanup_ret < 0) {
			LOG_ERR("stream start rollback failed (%d)", cleanup_ret);
		}
	}

	return ret;
}
