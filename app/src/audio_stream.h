/*
 * Copyright (c) 2026 Hsiu-Chi Tsai
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef M5STICKS3_AUDIO_STREAM_H_
#define M5STICKS3_AUDIO_STREAM_H_

#include <zephyr/audio/codec.h>
#include <zephyr/drivers/i2s.h>

/*
 * The caller must exclusively own these transport and codec directions before
 * calling either helper. A failed start rolls back those directions with DROP.
 */
int audio_stream_start(const struct device *i2s, enum i2s_dir transport_dir,
		       const struct device *codec, audio_dai_dir_t codec_dir);
int audio_stream_stop(const struct device *i2s, enum i2s_dir transport_dir,
		      const struct device *codec, audio_dai_dir_t codec_dir);

#endif /* M5STICKS3_AUDIO_STREAM_H_ */
