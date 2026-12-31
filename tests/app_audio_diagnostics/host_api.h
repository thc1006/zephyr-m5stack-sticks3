/* SPDX-License-Identifier: Apache-2.0 */
#ifndef APP_AUDIO_DIAGNOSTICS_HOST_API_H_
#define APP_AUDIO_DIAGNOSTICS_HOST_API_H_

/* The parts of the Zephyr API that the audio sources use. */
#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define CONFIG_APP_AUDIO 1
#define CONFIG_APP_AUDIO_RATE_SWEEP 1
#define CONFIG_APP_I2S_STRESS 1
#define CONFIG_APP_I2S_STRESS_CYCLES 7
#define CONFIG_APP_AUDIO_REC_SECONDS 1
#define CONFIG_APP_AUDIO_REC_GAIN_Q8 256
#define ARG_UNUSED(x) (void)(x)
#define ARRAY_SIZE(x) (sizeof(x) / sizeof((x)[0]))
#define BUILD_ASSERT(c, m) _Static_assert(c, m)
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define BIT(n) (1U << (n))
#define K_NO_WAIT 0
#define K_FOREVER (-1)
#define K_MSEC(ms) (ms)
#define LOG_MODULE_REGISTER(...)
#define LOG_LEVEL_INF 3
#define LOG_ERR(...) printk(__VA_ARGS__)
#define LOG_WRN(...) printk(__VA_ARGS__)
#define LOG_INF(...) printk(__VA_ARGS__)
#define LOG_DBG(...) printk(__VA_ARGS__)

struct device { int id; };
extern const struct device host_codec, host_i2s, host_amp;
#define DT_NODELABEL(n) n
#define HOST_DEVICE(n) (&host_##n)
#define DEVICE_DT_GET(n) HOST_DEVICE(n)
#define host_es8311 host_codec
#define host_i2s0 host_i2s
struct gpio_dt_spec { const struct device *port; };
struct i2c_dt_spec { const struct device *bus; };
#define GPIO_DT_SPEC_GET(...) { .port = &host_amp }
#define I2C_DT_SPEC_GET(...) { .bus = &host_codec }
#define GPIO_OUTPUT_INACTIVE 0

struct k_mutex { bool locked; };
#define K_MUTEX_DEFINE(n) struct k_mutex n
#define K_THREAD_DEFINE(n, size, fn, ...) \
	static void (*const n)(void *, void *, void *) __attribute__((used)) = fn
struct k_mem_slab {
	unsigned int free_count;
	bool owned[8];
	uint8_t blocks[8][1024];
};
#define K_MEM_SLAB_DEFINE_STATIC(n, size, count, align) \
	static struct k_mem_slab n = { .free_count = count }
typedef int atomic_t;
#define ATOMIC_INIT(n) (n)
static inline int atomic_get(atomic_t *p) { return *p; }
static inline int atomic_set(atomic_t *p, int v) { int old = *p; *p = v; return old; }

enum i2s_dir { I2S_DIR_RX, I2S_DIR_TX, I2S_DIR_BOTH };
enum i2s_trigger_cmd {
	I2S_TRIGGER_START, I2S_TRIGGER_STOP, I2S_TRIGGER_DRAIN,
	I2S_TRIGGER_DROP, I2S_TRIGGER_PREPARE
};
#define I2S_FMT_DATA_FORMAT_I2S 0
#define I2S_OPT_FRAME_CLK_CONTROLLER 0
#define I2S_OPT_BIT_CLK_CONTROLLER 0
#define I2S_OPT_FRAME_CLK_TARGET BIT(2)
#define I2S_OPT_BIT_CLK_TARGET BIT(1)
struct i2s_config {
	uint8_t word_size, channels, format, options;
	uint32_t frame_clk_freq;
	struct k_mem_slab *mem_slab;
	size_t block_size;
	int32_t timeout;
};
typedef uint8_t audio_dai_dir_t;
#define AUDIO_DAI_DIR_TX BIT(0)
#define AUDIO_DAI_DIR_RX BIT(1)
#define AUDIO_DAI_DIR_TXRX (AUDIO_DAI_DIR_TX | AUDIO_DAI_DIR_RX)
typedef enum {
	AUDIO_ROUTE_BYPASS, AUDIO_ROUTE_PLAYBACK, AUDIO_ROUTE_PLAYBACK_CAPTURE, AUDIO_ROUTE_CAPTURE
} audio_route_t;
#define AUDIO_DAI_TYPE_I2S 0
#define AUDIO_PROPERTY_OUTPUT_VOLUME 0
#define AUDIO_CHANNEL_ALL 11
typedef union { int32_t vol; } audio_property_value_t;
struct audio_codec_cfg {
	uint32_t mclk_freq;
	int dai_type;
	union { struct i2s_config i2s; } dai_cfg;
	audio_route_t dai_route;
};

int printk(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
bool device_is_ready(const struct device *dev);
int device_init(const struct device *dev);
bool gpio_is_ready_dt(const struct gpio_dt_spec *spec);
int gpio_pin_configure_dt(const struct gpio_dt_spec *spec, int flags);
int gpio_pin_set_dt(const struct gpio_dt_spec *spec, int value);
int i2c_reg_read_byte_dt(const struct i2c_dt_spec *spec, uint8_t reg, uint8_t *value);
int k_mutex_lock(struct k_mutex *mutex, int timeout);
int k_mutex_unlock(struct k_mutex *mutex);
void k_msleep(int ms);
uint32_t k_cycle_get_32(void);
uint64_t k_cyc_to_us_floor64(uint64_t cycles);
unsigned int k_mem_slab_num_free_get(struct k_mem_slab *slab);
int k_mem_slab_alloc(struct k_mem_slab *slab, void **block, int timeout);
void k_mem_slab_free(struct k_mem_slab *slab, void *block);
int i2s_configure(const struct device *dev, enum i2s_dir dir, const struct i2s_config *cfg);
int i2s_trigger(const struct device *dev, enum i2s_dir dir, enum i2s_trigger_cmd cmd);
int i2s_write(const struct device *dev, void *block, size_t size);
int i2s_buf_write(const struct device *dev, void *block, size_t size);
int i2s_buf_read(const struct device *dev, void *block, size_t *size);
int audio_codec_configure(const struct device *dev, struct audio_codec_cfg *cfg);
int audio_codec_start(const struct device *dev, audio_dai_dir_t dir);
int audio_codec_stop(const struct device *dev, audio_dai_dir_t dir);
int audio_codec_set_property(const struct device *dev, int prop, int channel,
			     audio_property_value_t value);
int audio_codec_apply_properties(const struct device *dev);

#endif
