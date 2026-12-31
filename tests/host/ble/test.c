/* SPDX-License-Identifier: Apache-2.0 */
#include <stdio.h>
#include <string.h>
#include "fakes.h"
#include "app/src/ble.c"

static const struct app_status sample_a = {
	.uptime_ms = INT64_C(0x11223344) * 1000,
	.bat_mv = 0x1234,
	.accel = {{9, 806650}, {-9, -806650}, {0, 0}},
};
static const struct app_status sample_b = {
	.uptime_ms = INT64_C(0x55667788) * 1000,
	.bat_mv = -1,
	.accel = {{19, 613300}, {-19, -613300}, {0, 0}},
};
static const uint8_t wire_a[12] = {
	0x44, 0x33, 0x22, 0x11, 0x34, 0x12, 0xe8, 0x03, 0x18, 0xfc, 0, 0,
};
static const uint8_t wire_b[12] = {
	0x88, 0x77, 0x66, 0x55, 0xff, 0xff, 0xd0, 0x07, 0x30, 0xf8, 0, 0,
};
static atomic_bool check_coherence, threads_start;
static atomic_uint mixed_payloads;
static _Thread_local uint8_t last_ad[14], last_notify[12];
static _Thread_local unsigned int ad_calls, notify_calls;
static int enable_error, adv_error;
static bool interleave_gatt;

static void check_payload(const uint8_t *p)
{
	if (atomic_load(&check_coherence) &&
	    memcmp(p, wire_a, sizeof(wire_a)) != 0 &&
	    memcmp(p, wire_b, sizeof(wire_b)) != 0) {
		atomic_fetch_add(&mixed_payloads, 1);
	}
}

int bt_enable(void *callback) { assert(spin_depth == 0); return enable_error; }

static int capture_ad(const struct bt_data *ad, size_t count)
{
	assert(spin_depth == 0);
	assert(count == 3 && ad[2].type == BT_DATA_MANUFACTURER_DATA);
	assert(ad[2].data_len == sizeof(last_ad));
	memcpy(last_ad, ad[2].data, sizeof(last_ad));
	assert(last_ad[0] == 0xff && last_ad[1] == 0xff);
	check_payload(last_ad + 2);
	ad_calls++;
	return adv_error;
}

int bt_le_adv_start(const struct bt_le_adv_param *p, const struct bt_data *ad,
		    size_t count, const struct bt_data *sd, size_t sd_count)
{ return capture_ad(ad, count); }

int bt_le_adv_update_data(const struct bt_data *ad, size_t count,
			 const struct bt_data *sd, size_t sd_count)
{ return capture_ad(ad, count); }

ssize_t bt_gatt_attr_read(struct bt_conn *conn, const struct bt_gatt_attr *attr,
			  void *buf, uint16_t len, uint16_t offset,
			  const void *value, uint16_t value_len)
{
	assert(spin_depth == 0 && value_len == sizeof(wire_a));
	if (offset > value_len) {
		return -7;
	}
	size_t copied = len < value_len - offset ? len : value_len - offset;

	if (interleave_gatt && offset == 0 && copied == sizeof(wire_a)) {
		/* Model a publisher update while the API is copying a value. */
		memcpy(buf, value, 6);
		pack_telemetry(&sample_b);
		memcpy((uint8_t *)buf + 6, (const uint8_t *)value + 6, copied - 6);
	} else {
		memcpy(buf, (const uint8_t *)value + offset, copied);
	}
	if (offset == 0 && copied == sizeof(wire_a)) {
		check_payload(buf);
	}
	return (ssize_t)copied;
}

int bt_gatt_notify(struct bt_conn *conn, const struct bt_gatt_attr *attr,
		   const void *data, uint16_t length)
{
	assert(spin_depth == 0 && length == sizeof(last_notify));
	memcpy(last_notify, data, sizeof(last_notify));
	check_payload(last_notify);
	notify_calls++;
	return 0;
}

static void *publisher(void *unused)
{
	while (!atomic_load(&threads_start)) {
		sched_yield();
	}
	for (unsigned int i = 0; i < 100000; i++) {
		fake_now += 1000;
		ble_update((i & 1U) ? &sample_a : &sample_b);
	}
	return NULL;
}

static void *reader(void *unused)
{
	uint8_t data[12];

	while (!atomic_load(&threads_start)) {
		sched_yield();
	}
	for (unsigned int i = 0; i < 100000; i++) {
		assert(telem_read(NULL, NULL, data, sizeof(data), 0) == sizeof(data));
	}
	return NULL;
}

static void *advertiser(void *unused)
{
	while (!atomic_load(&threads_start)) {
		sched_yield();
	}
	for (unsigned int i = 0; i < 100000; i++) {
		adv_work_handler(NULL);
	}
	return NULL;
}

int main(int argc, char **argv)
{
	const char *name = argc > 1 ? argv[1] : "wire";
	uint8_t data[16];

	pack_telemetry(&sample_a);
	if (strcmp(name, "wire") == 0) {
		assert(telem_read(NULL, NULL, data, 12, 0) == 12);
		assert(memcmp(data, wire_a, 12) == 0);
		adv_work_handler(NULL);
		assert(memcmp(last_ad + 2, wire_a, 12) == 0);
		pack_telemetry(&sample_b);
		assert(telem_read(NULL, NULL, data, 12, 0) == 12);
		assert(memcmp(data, wire_b, 12) == 0);
	} else if (strcmp(name, "partial") == 0) {
		for (uint16_t offset = 0; offset <= 14; offset++) {
			for (uint16_t len = 0; len <= 14; len++) {
				memset(data, 0xa5, sizeof(data));
				ssize_t n = telem_read(NULL, NULL, data + 1, len, offset);
				ssize_t expected = offset > 12 ? -7 :
					(len < 12 - offset ? len : 12 - offset);
				assert(n == expected && data[0] == 0xa5);
				if (n > 0) {
					assert(memcmp(data + 1, wire_a + offset, (size_t)n) == 0);
				}
				for (size_t i = 1 + (n > 0 ? (size_t)n : 0);
				     i < sizeof(data); i++) {
					assert(data[i] == 0xa5);
				}
			}
		}
	} else if (strcmp(name, "lifecycle") == 0) {
		enable_error = -EIO;
		assert(ble_init() == -EIO && ad_calls == 0);
		enable_error = 0;
		adv_error = -EIO;
		assert(ble_init() == -EIO);
		adv_error = 0;
		assert(ble_init() == 0 && ble_is_advertising());
		fake_now = 1000;
		ble_update(&sample_a);
		assert(memcmp(last_ad + 2, wire_a, 12) == 0);
		assert(memcmp(last_notify, wire_a, 12) == 0);
		unsigned int saved_ad_calls = ad_calls;

		connected(NULL, 0);
		assert(ble_conn_count() == 1 && !ble_is_advertising());
		fake_now = 2000;
		ble_update(&sample_b);
		assert(ad_calls == saved_ad_calls && notify_calls == 2);
		assert(memcmp(last_notify, wire_b, 12) == 0);
		disconnected(NULL, 0);
		assert(ble_conn_count() == 0 && ble_is_advertising());
		assert(memcmp(last_ad + 2, wire_b, 12) == 0);
	} else if (strcmp(name, "read_interleave") == 0) {
		interleave_gatt = true;
		assert(telem_read(NULL, NULL, data, 12, 0) == 12);
		assert(memcmp(data, wire_a, 12) == 0);
	} else if (strcmp(name, "concurrent") == 0) {
		pthread_t threads[3];

		adv_work_handler(NULL);
		atomic_store(&check_coherence, true);
		assert(pthread_create(&threads[0], NULL, publisher, NULL) == 0);
		assert(pthread_create(&threads[1], NULL, reader, NULL) == 0);
		assert(pthread_create(&threads[2], NULL, advertiser, NULL) == 0);
		atomic_store(&threads_start, true);
		for (size_t i = 0; i < 3; i++) {
			assert(pthread_join(threads[i], NULL) == 0);
		}
		assert(atomic_load(&mixed_payloads) == 0);
	} else {
		return 2;
	}
	printf("ble: %s passed\n", name);
	return 0;
}
