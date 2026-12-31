/* SPDX-License-Identifier: Apache-2.0 */
#include "host_api.h"
#include <stdarg.h>

/* Included, because the functions under test are static. */
#include "../../app/src/audio.c"
#include "../../app/src/audio_stream.c"

const struct device host_codec = { 1 }, host_i2s = { 2 }, host_amp = { 3 };

enum event { AMP_OFF, CODEC_STOP, TRANSPORT_DROP };
static struct {
	unsigned int writes, reads, starts, stops, drops, amp_offs, events;
	unsigned int fail_write, fail_read, fail_start, fail_stop, fail_drop;
	unsigned int allocations, fail_alloc, tail_blocks;
	unsigned int census_drop;
	int tx_census_delta, rx_census_delta;
	bool stopped;
	int amp_on_error, amp_off_error;
	uint32_t rate;
	uint64_t time_us;
	enum event cleanup[8];
	char log[32768];
	size_t log_used;
} fake;

int printk(const char *fmt, ...)
{
	va_list args;
	int len;

	va_start(args, fmt);
	len = vsnprintf(fake.log + fake.log_used, sizeof(fake.log) - fake.log_used, fmt, args);
	va_end(args);
	assert(len >= 0 && (size_t)len < sizeof(fake.log) - fake.log_used);
	fake.log_used += (size_t)len;
	return len;
}

static void record_event(enum event event)
{
	if (fake.amp_offs) {
		assert(fake.events < ARRAY_SIZE(fake.cleanup));
		fake.cleanup[fake.events++] = event;
	}
}

bool device_is_ready(const struct device *dev) { return true; }
int device_init(const struct device *dev) { return 0; }
bool gpio_is_ready_dt(const struct gpio_dt_spec *spec) { return true; }
int gpio_pin_configure_dt(const struct gpio_dt_spec *spec, int flags) { return 0; }

int gpio_pin_set_dt(const struct gpio_dt_spec *spec, int value)
{
	if (value) {
		return fake.amp_on_error;
	}
	fake.amp_offs++;
	record_event(AMP_OFF);
	return fake.amp_off_error;
}

int k_mutex_lock(struct k_mutex *mutex, int timeout)
{
	if (mutex->locked) {
		return -EBUSY;
	}
	mutex->locked = true;
	return 0;
}

int k_mutex_unlock(struct k_mutex *mutex) { mutex->locked = false; return 0; }
void k_msleep(int ms) { fake.time_us += (uint64_t)ms * 1000U; }
uint32_t k_cycle_get_32(void) { return (uint32_t)fake.time_us; }
uint64_t k_cyc_to_us_floor64(uint64_t cycles) { return cycles; }

unsigned int k_mem_slab_num_free_get(struct k_mem_slab *slab) { return slab->free_count; }

int k_mem_slab_alloc(struct k_mem_slab *slab, void **block, int timeout)
{
	if (++fake.allocations == fake.fail_alloc) {
		*block = NULL;
		return -ENOMEM;
	}
	for (size_t i = 0; i < ARRAY_SIZE(slab->blocks); i++) {
		if (!slab->owned[i]) {
			slab->owned[i] = true;
			slab->free_count--;
			*block = slab->blocks[i];
			return 0;
		}
	}
	*block = NULL;
	return -ENOMEM;
}

void k_mem_slab_free(struct k_mem_slab *slab, void *block)
{
	for (size_t i = 0; i < ARRAY_SIZE(slab->blocks); i++) {
		if (block == slab->blocks[i]) {
			assert(slab->owned[i]);
			slab->owned[i] = false;
			slab->free_count++;
			return;
		}
	}
	assert(false);
}

int i2s_configure(const struct device *dev, enum i2s_dir dir, const struct i2s_config *cfg)
{
	fake.rate = cfg->frame_clk_freq;
	return 0;
}

int i2s_trigger(const struct device *dev, enum i2s_dir dir, enum i2s_trigger_cmd cmd)
{
	if (cmd == I2S_TRIGGER_START) {
		fake.stopped = false;
	} else if (cmd == I2S_TRIGGER_STOP || cmd == I2S_TRIGGER_DRAIN) {
		fake.stopped = true;
		fake.tail_blocks = 1;
	}
	if (cmd == I2S_TRIGGER_DROP) {
		record_event(TRANSPORT_DROP);
		if (++fake.drops == fake.fail_drop) {
			return -ENOSPC;
		}
		if (fake.drops == fake.census_drop) {
			tx_slab.free_count += fake.tx_census_delta;
			rx_slab.free_count += fake.rx_census_delta;
		}
	}
	return 0;
}

int i2s_write(const struct device *dev, void *block, size_t size)
{
	int ret = i2s_buf_write(dev, block, size);

	if (!ret) {
		k_mem_slab_free(&tx_slab, block);
	}
	return ret;
}

int i2s_buf_write(const struct device *dev, void *block, size_t size)
{
	assert(size == BLOCK_SIZE);
	return ++fake.writes == fake.fail_write ? -EPIPE : 0;
}

int i2s_buf_read(const struct device *dev, void *block, size_t *size)
{
	int16_t *samples = block;

	if (++fake.reads == fake.fail_read) {
		return -EPIPE;
	}
	if (fake.stopped) {
		if (fake.tail_blocks == 0) {
			return -EIO;
		}
		fake.tail_blocks--;
	}
	assert(*size == BLOCK_SIZE);
	for (unsigned int i = 0; i < BLOCK_FRAMES; i++) {
		samples[2U * i] = (int16_t)(i & 1U);
		samples[2U * i + 1U] = 0;
	}
	fake.time_us += (uint64_t)BLOCK_FRAMES * 1000000U / fake.rate;
	return 0;
}

int audio_codec_configure(const struct device *dev, struct audio_codec_cfg *cfg) { return 0; }
int audio_codec_start(const struct device *dev, audio_dai_dir_t dir)
{
	return ++fake.starts == fake.fail_start ? -EBUSY : 0;
}

int audio_codec_stop(const struct device *dev, audio_dai_dir_t dir)
{
	record_event(CODEC_STOP);
	return ++fake.stops == fake.fail_stop ? -ETIMEDOUT : 0;
}

int audio_codec_set_property(const struct device *dev, int prop, int channel,
			     audio_property_value_t value)
{
	return 0;
}
int audio_codec_apply_properties(const struct device *dev) { return 0; }

int i2c_reg_read_byte_dt(const struct i2c_dt_spec *spec, uint8_t reg, uint8_t *value)
{
	/* Values that let the sweep pass. They do not test the codec. */
	static const uint8_t regs[] = { 0, 0x3f, 0, 0x10, 0, 0, 3, 0, 0xff, 0x0c, 0x4c };

	assert(reg < ARRAY_SIZE(regs));
	*value = reg == 4 ? (fake.rate <= 16000U ? 0x20 : 0x10) : regs[reg];
	return 0;
}

static void reset(void)
{
	memset(&fake, 0, sizeof(fake));
	memset(&tx_slab, 0, sizeof(tx_slab));
	memset(&rx_slab, 0, sizeof(rx_slab));
	tx_slab.free_count = rx_slab.free_count = BLOCK_COUNT;
	ready = true;
}

static void check_sweep(int expected)
{
	int result = sweep_one(AUDIO_SAMPLE_RATE);

	if (result != expected) {
		fprintf(stderr, "expected %d, got %d\n%s", expected, result, fake.log);
		assert(result == expected);
	}
	assert(fake.amp_offs == 1);
	assert(fake.events == 4);
	assert(fake.cleanup[0] == AMP_OFF);
	assert(fake.cleanup[1] == CODEC_STOP);
	assert(fake.cleanup[2] == TRANSPORT_DROP);
	assert(fake.cleanup[3] == TRANSPORT_DROP);
	assert(strstr(fake.log, expected ? "FAIL(io)" : "PASS"));
	if (expected) {
		assert(!strstr(fake.log, "PASS"));
	}
}

static void check_stress(int expected)
{
	int result = audio_i2s_stress();

	if (result != expected) {
		fprintf(stderr, "expected %d, got %d\n%s", expected, result, fake.log);
		assert(result == expected);
	}
	assert(ready);
	assert(!audio_session_lock.locked);
	assert(strstr(fake.log, expected ? "STRESS FAILED" : "STRESS PASSED"));
	if (expected) {
		assert(!strstr(fake.log, "STRESS PASSED"));
	}
}

int main(void)
{
	unsigned int cases = 0;

	reset();
	check_sweep(0);
	cases++;
	unsigned int reads = fake.reads;
	unsigned int writes = fake.writes;

	/* Every combination of the three cleanup errors. */
	for (unsigned int faults = 1; faults < 8; faults++) {
		reset();
		fake.amp_off_error = faults & 1U ? -EIO : 0;
		fake.fail_stop = faults & 2U ? 2 : 0;
		fake.fail_drop = faults & 4U ? 3 : 0;
		check_sweep(faults & 1U ? -EIO : (faults & 2U ? -ETIMEDOUT : -ENOSPC));
		cases++;
	}

	/* An earlier error is returned even when the cleanup fails too. */
	for (unsigned int call = 1; call <= reads; call++) {
		reset();
		fake.fail_read = call;
		fake.amp_off_error = -EIO;
		fake.fail_stop = 2;
		fake.fail_drop = 3;
		check_sweep(-EPIPE);
		cases++;
	}
	/* Writes 1 and 2 are the pre-queue, which returns before this cleanup. */
	for (unsigned int call = 3; call <= writes; call++) {
		reset();
		fake.fail_write = call;
		fake.amp_off_error = -EIO;
		check_sweep(-EPIPE);
		cases++;
	}
	reset();
	fake.amp_on_error = -EACCES;
	fake.amp_off_error = -EIO;
	check_sweep(-EACCES);
	cases++;
	for (unsigned int call = 1; call <= 2; call++) {
		reset();
		fake.fail_start = call;
		fake.amp_off_error = -EIO;
		check_sweep(-EBUSY);
		cases++;
	}
	reset();
	check_stress(0);
	assert(tx_slab.free_count == BLOCK_COUNT);
	assert(rx_slab.free_count == BLOCK_COUNT);
	cases++;
	unsigned int allocations = fake.allocations;
	unsigned int final_drop = fake.drops - 1U;

	for (unsigned int call = 1; call <= allocations; call++) {
		reset();
		fake.fail_alloc = call;
		check_stress(-EIO);
		assert(tx_slab.free_count == BLOCK_COUNT);
		assert(rx_slab.free_count == BLOCK_COUNT);
		cases++;
	}
	/* Change the counts after the last cycle, where only the final check sees it. */
	for (int delta = -1; delta <= 1; delta += 2) {
		for (unsigned int dir = 0; dir < 2; dir++) {
			reset();
			fake.census_drop = final_drop;
			fake.tx_census_delta = dir == 0 ? delta : 0;
			fake.rx_census_delta = dir == 1 ? delta : 0;
			check_stress(-EIO);
			cases++;
		}
	}
	printf("audio diagnostics: %u cases passed\n", cases);
	return 0;
}
