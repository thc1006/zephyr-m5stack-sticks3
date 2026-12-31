/* SPDX-License-Identifier: Apache-2.0 */
#ifndef HEARTBEAT_FAKES_H
#define HEARTBEAT_FAKES_H
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#define CONFIG_BOARD "host"
#define ARG_UNUSED(x) (void)(x)
#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))
#define IS_ENABLED(x) 0
#define BUILD_ASSERT(x, ...) _Static_assert(x, __VA_ARGS__)
#define DT_NODELABEL(x) 0
#define DEVICE_DT_GET(x) (&fake_device)
#define INPUT_CALLBACK_DEFINE(...)
#define INPUT_EV_KEY 1
#define INPUT_KEY_0 1
#define INPUT_KEY_1 2
#define K_MSEC(x) (x)
#define K_SEM_DEFINE(name, initial, maximum) int name
struct device { int unused; };
static const struct device fake_device;
struct sensor_value { int32_t val1; int32_t val2; };
struct input_event { unsigned int type, code; int value; };
typedef long atomic_val_t;
typedef long atomic_t;
#define ATOMIC_INIT(x) (x)
static inline long atomic_get(const atomic_t *a) { return *a; }
static inline void atomic_set(atomic_t *a, long v) { *a = v; }
static inline bool device_is_ready(const struct device *d) { return true; }
static inline int gpio_pin_get_raw(const struct device *d, unsigned int p) { return 1; }
static inline void k_sem_give(int *s) {}
int k_sem_take(int *s, uint32_t ms);
int printk(const char *format, ...);
#endif
