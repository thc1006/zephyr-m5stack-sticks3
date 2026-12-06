/* Copyright (c) 2026 Hsiu-Chi Tsai
 * SPDX-License-Identifier: Apache-2.0
 */
#include "ir.h"
#include "ir_pulses.h"

#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/pulse_io.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/atomic.h>

LOG_MODULE_REGISTER(ir_rmt, LOG_LEVEL_INF);

#define TX_CHANNEL 0U
#define RX_CHANNEL 4U
#define RX_CAPACITY 128U

BUILD_ASSERT(DT_NODE_HAS_STATUS(DT_ALIAS(pulse_io0), okay), "RMT overlay is required");
static const struct device *const rmt = DEVICE_DT_GET(DT_ALIAS(pulse_io0));
static const struct gpio_dt_spec amp = GPIO_DT_SPEC_GET(DT_NODELABEL(sound_amp), amp_gpios);
static struct pulse_io_channel *tx_channel;
static struct pulse_io_channel *rx_channel;
static struct pulse_symbol tx_symbols[IR_NEC_PULSES];
static struct pulse_symbol rx_symbols[RX_CAPACITY];
static struct ir_pulse tx_pulses[IR_NEC_PULSES];
static struct ir_pulse rx_pulses[RX_CAPACITY];
static struct k_spinlock frame_lock;
static struct nec_frame last_frame;
static bool have_frame;
static atomic_t ready;
static atomic_t sent;
static atomic_t received;
static atomic_t edges;
K_MUTEX_DEFINE(transport_lock);
K_SEM_DEFINE(rx_start, 0, 1);

static bool stop_after_error(struct pulse_io_channel *channel)
{
	int ret = pulse_io_stop(rmt, channel);

	if (ret != 0) {
		atomic_clear(&ready);
		LOG_ERR("RMT stop failed: %d; reset required", ret);
		return false;
	}
	return true;
}

static void rx_thread(void *p1, void *p2, void *p3)
{
	ARG_UNUSED(p1);
	ARG_UNUSED(p2);
	ARG_UNUSED(p3);
	while (true) {
		k_sem_take(&rx_start, K_FOREVER);
		while (atomic_get(&ready) != 0) {
			size_t count = 0U;
			struct nec_frame frame;
			int ret;

			k_mutex_lock(&transport_lock, K_FOREVER);
			if (atomic_get(&ready) == 0) {
				k_mutex_unlock(&transport_lock);
				break;
			}
			ret = pulse_io_receive_sync(rmt, rx_channel,
				&(struct pulse_io_rx_req){.symbols = rx_symbols,
					.capacity = ARRAY_SIZE(rx_symbols)}, &count, K_MSEC(250));
			if (ret == 0 && count > ARRAY_SIZE(rx_symbols)) {
				ret = -EOVERFLOW;
			}
			if (ret != 0) {
				(void)stop_after_error(rx_channel);
			}
			k_mutex_unlock(&transport_lock);
			if (ret != 0 || count > ARRAY_SIZE(rx_symbols)) {
				if (ret != -ETIMEDOUT) {
					LOG_WRN("RX failed: %d, count %u", ret,
						(unsigned int)count);
					k_msleep(20);
				}
				continue;
			}
			for (size_t i = 0U; i < count; i++) {
				rx_pulses[i] = (struct ir_pulse){rx_symbols[i].duration,
					rx_symbols[i].level};
				if (i > 0U && rx_symbols[i].level != rx_symbols[i - 1U].level) {
					atomic_inc(&edges);
				}
			}
			ret = ir_nec_decode_pulses(rx_pulses, count, &frame);
			k_spinlock_key_t key = k_spin_lock(&frame_lock);

			if (ret == NEC_DECODE_OK) {
				last_frame = frame;
				have_frame = true;
				atomic_inc(&received);
			} else if (ret == NEC_DECODE_REPEAT && have_frame) {
				atomic_inc(&received);
			}
			k_spin_unlock(&frame_lock, key);
		}
	}
}

K_THREAD_DEFINE(ir_rmt_worker, 3072, rx_thread, NULL, NULL, NULL, 7, 0, 0);

bool ir_ready(void)
{
	return atomic_get(&ready) != 0;
}

void ir_tx_nec(uint8_t addr, uint8_t cmd)
{
	size_t count;
	int ret;

	k_mutex_lock(&transport_lock, K_FOREVER);
	if (!ir_ready()) {
		k_mutex_unlock(&transport_lock);
		return;
	}
	count = ir_nec_encode_pulses(addr, cmd, tx_pulses, ARRAY_SIZE(tx_pulses));
	for (size_t i = 0U; i < count; i++) {
		tx_symbols[i] = (struct pulse_symbol){.duration = tx_pulses[i].duration_us,
			.level = tx_pulses[i].level};
	}
	ret = pulse_io_transmit_sync(rmt, tx_channel,
		&(struct pulse_io_tx_req){.symbols = tx_symbols, .count = count}, K_MSEC(500));
	if (ret != 0) {
		(void)stop_after_error(tx_channel);
		LOG_ERR("TX failed: %d", ret);
	} else {
		atomic_inc(&sent);
		LOG_INF("ir_tx addr=0x%02x cmd=0x%02x", addr, cmd);
	}
	k_mutex_unlock(&transport_lock);
}

void ir_tx_test(void)
{
	ir_tx_nec(0x04U, 0x1BU);
}

uint32_t ir_tx_count(void)
{
	return (uint32_t)atomic_get(&sent);
}

uint32_t ir_rx_count(void)
{
	return (uint32_t)atomic_get(&received);
}

uint32_t ir_rx_edges(void)
{
	return (uint32_t)atomic_get(&edges);
}

bool ir_rx_last(uint8_t *addr, uint8_t *cmd)
{
	k_spinlock_key_t key = k_spin_lock(&frame_lock);
	bool valid = have_frame && addr != NULL && cmd != NULL;

	if (valid) {
		*addr = last_frame.addr;
		*cmd = last_frame.cmd;
	}
	k_spin_unlock(&frame_lock, key);
	return valid;
}

static void release_channel(struct pulse_io_channel **channel)
{
	if (*channel != NULL) {
		int ret = pulse_io_channel_release(rmt, *channel);

		if (ret == 0) {
			*channel = NULL;
		} else {
			LOG_ERR("Channel release failed: %d", ret);
		}
	}
}

int ir_init(void)
{
	struct pulse_io_caps caps;
	struct pulse_io_config tx_cfg = {.mode = PULSE_IO_MODE_SYMBOL, .dir = PULSE_IO_DIR_TX,
		.resolution_hz = 1000000U, .carrier_en = true, .carrier_hz = 38000U,
		.carrier_duty_pct = 33U, .idle_high = false};
	struct pulse_io_config rx_cfg = {.mode = PULSE_IO_MODE_SYMBOL, .dir = PULSE_IO_DIR_RX,
		.resolution_hz = 1000000U, .rx_idle_threshold_ticks = 12000U,
		.rx_filter_ticks = 50U, .idle_high = true};
	int ret;

	if (ir_ready()) {
		return 0;
	}
	if (tx_channel != NULL || rx_channel != NULL) {
		return -EIO;
	}
	if (!device_is_ready(rmt) || !gpio_is_ready_dt(&amp)) {
		return -ENODEV;
	}
	ret = gpio_pin_configure_dt(&amp, GPIO_OUTPUT_INACTIVE);
	if (ret != 0) {
		return ret;
	}
	ret = pulse_io_get_capabilities(rmt, &caps);
	if (ret != 0) {
		return ret;
	}
	if (!caps.supports_tx || !caps.supports_rx || !caps.tx_carrier ||
	    (caps.modes & PULSE_IO_MODE_SYMBOL) == 0U ||
	    (caps.tx_channel_mask & BIT(TX_CHANNEL)) == 0U ||
	    (caps.rx_channel_mask & BIT(RX_CHANNEL)) == 0U ||
	    caps.rx_idle_threshold_max < rx_cfg.rx_idle_threshold_ticks ||
	    caps.rx_filter_max_ticks < rx_cfg.rx_filter_ticks) {
		return -ENOTSUP;
	}
	ret = pulse_io_channel_get(rmt, TX_CHANNEL, &tx_channel);
	if (ret == 0) {
		ret = pulse_io_channel_get(rmt, RX_CHANNEL, &rx_channel);
	}
	if (ret == 0) {
		ret = pulse_io_channel_configure(rmt, tx_channel, &tx_cfg);
	}
	if (ret == 0) {
		ret = pulse_io_channel_configure(rmt, rx_channel, &rx_cfg);
	}
	if (ret != 0) {
		release_channel(&rx_channel);
		release_channel(&tx_channel);
		return ret;
	}
	atomic_set(&ready, 1);
	k_sem_give(&rx_start);
	LOG_INF("RMT configured; verify IR supply and optical operation on the board");
	return 0;
}
