/* SPDX-License-Identifier: Apache-2.0 */
#ifndef BLE_FAKES_H
#define BLE_FAKES_H
#include <assert.h>
#include <errno.h>
#include <limits.h>
#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <sys/types.h>
#define CONFIG_APP_BLE 1
#define CONFIG_BT_DEVICE_NAME "StickS3"
#define ARG_UNUSED(x) (void)(x)
#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))
#define __packed __attribute__((packed))
#define LOG_MODULE_REGISTER(...)
#define LOG_INF(...)
#define LOG_ERR(...)
#define LOG_WRN(...)
struct sensor_value { int32_t val1, val2; };
static int64_t fake_now;
static inline int64_t k_uptime_get(void) { return fake_now; }
typedef _Atomic long atomic_t;
#define ATOMIC_INIT(x) (x)
static inline long atomic_get(const atomic_t *a) { return atomic_load(a); }
static inline void atomic_set(atomic_t *a, long v) { atomic_store(a, v); }
static inline void atomic_inc(atomic_t *a) { atomic_fetch_add(a, 1); }
static inline void atomic_dec(atomic_t *a) { atomic_fetch_sub(a, 1); }
struct k_spinlock { atomic_bool locked; };
typedef unsigned int k_spinlock_key_t;
static _Thread_local unsigned int spin_depth;
static inline k_spinlock_key_t k_spin_lock(struct k_spinlock *lock)
{
	while (atomic_exchange_explicit(&lock->locked, true, memory_order_acquire)) {
		sched_yield();
	}
	spin_depth++;
	return 0;
}
static inline void k_spin_unlock(struct k_spinlock *lock, k_spinlock_key_t key)
{
	assert(spin_depth == 1);
	spin_depth--;
	atomic_store_explicit(&lock->locked, false, memory_order_release);
}
static inline uint16_t sys_cpu_to_le16(uint16_t v)
{
	uint16_t result;
	uint8_t *p = (uint8_t *)&result;

	p[0] = v;
	p[1] = v >> 8;
	return result;
}
static inline uint32_t sys_cpu_to_le32(uint32_t v)
{
	uint32_t result;
	uint8_t *p = (uint8_t *)&result;

	p[0] = v;
	p[1] = v >> 8;
	p[2] = v >> 16;
	p[3] = v >> 24;
	return result;
}
static inline void sys_put_le16(uint16_t v, uint8_t *p) { p[0] = v; p[1] = v >> 8; }
struct k_work { void (*handler)(struct k_work *); };
#define K_WORK_DEFINE(name, fn) struct k_work name = { fn }
static inline int k_work_submit(struct k_work *w) { w->handler(w); return 1; }
struct bt_conn { int unused; };
struct bt_conn_cb {
	void (*connected)(struct bt_conn *conn, uint8_t err);
	void (*disconnected)(struct bt_conn *conn, uint8_t reason);
};
#define BT_CONN_CB_DEFINE(name) struct bt_conn_cb name
struct bt_uuid { uint8_t type; };
struct bt_uuid_128 { struct bt_uuid uuid; uint8_t val[16]; };
#define BT_UUID_128_ENCODE(...) 0
#define BT_UUID_INIT_128(...) {0}
struct bt_gatt_attr { uint16_t handle; };
#define BT_GATT_SERVICE_DEFINE(name, ...) struct { struct bt_gatt_attr attrs[4]; } name
struct bt_data { uint8_t type, data_len; const uint8_t *data; };
#define BT_DATA(t, d, n) { (t), (n), (const uint8_t *)(d) }
#define BT_DATA_BYTES(t, ...) \
	BT_DATA(t, ((const uint8_t[]){__VA_ARGS__}), sizeof((uint8_t[]){__VA_ARGS__}))
#define BT_DATA_FLAGS 1
#define BT_DATA_NAME_COMPLETE 9
#define BT_DATA_MANUFACTURER_DATA 255
#define BT_LE_AD_GENERAL 2
#define BT_LE_AD_NO_BREDR 4
struct bt_le_adv_param { int unused; };
static const struct bt_le_adv_param fake_params;
#define BT_LE_ADV_CONN_FAST_1 (&fake_params)
int bt_enable(void *callback);
int bt_le_adv_start(const struct bt_le_adv_param *param, const struct bt_data *ad,
		    size_t count, const struct bt_data *sd, size_t sd_count);
int bt_le_adv_update_data(const struct bt_data *ad, size_t count,
			 const struct bt_data *sd, size_t sd_count);
ssize_t bt_gatt_attr_read(struct bt_conn *conn, const struct bt_gatt_attr *attr,
			  void *buf, uint16_t len, uint16_t offset,
			  const void *value, uint16_t value_len);
int bt_gatt_notify(struct bt_conn *conn, const struct bt_gatt_attr *attr,
		   const void *data, uint16_t length);
#endif
