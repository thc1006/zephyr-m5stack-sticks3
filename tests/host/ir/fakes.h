/* SPDX-License-Identifier: Apache-2.0 */
#ifndef IR_FAKES_H
#define IR_FAKES_H
#include <assert.h>
#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#define CONFIG_APP_IR 1
#define ARG_UNUSED(x) (void)(x)
#define BIT(x) (1U << (x))
#define LOG_MODULE_REGISTER(...)
#define LOG_INF(...)
#define LOG_ERR(...)
#define DT_NODELABEL(x) 0
#define DT_PATH(x) 0
#ifndef HOST_NO_RX
#define HOST_NO_RX 0
#endif
#define DT_NODE_HAS_PROP(n, p) (!HOST_NO_RX)
#define DEVICE_DT_GET(x) (&fake_device)
#define GPIO_DT_SPEC_GET(n, p) { &fake_device, 10 }
#define GPIO_INPUT 1
#define GPIO_INT_EDGE_BOTH 2
#define GPIO_INT_DISABLE 0
struct device { int unused; };
static const struct device fake_device;
struct gpio_dt_spec { const struct device *port; unsigned int pin; };
struct gpio_callback {
	void (*handler)(const struct device *dev, struct gpio_callback *cb, uint32_t pins);
};
static struct gpio_callback *callback;
static uint32_t cycles;
static int level;
static int interrupt_mode;
static inline bool device_is_ready(const struct device *d) { return true; }
static inline bool gpio_is_ready_dt(const struct gpio_dt_spec *s) { return true; }
static inline int gpio_pin_configure_dt(const struct gpio_dt_spec *s, int f) { return 0; }
static inline int gpio_pin_get_dt(const struct gpio_dt_spec *s) { return level; }
static inline void gpio_init_callback(struct gpio_callback *cb,
	void (*fn)(const struct device *, struct gpio_callback *, uint32_t), unsigned int p)
{ cb->handler = fn; }
static inline int gpio_add_callback(const struct device *d, struct gpio_callback *cb)
{ callback = cb; return 0; }
static inline int gpio_pin_interrupt_configure_dt(const struct gpio_dt_spec *s, int f)
{ interrupt_mode = f; return 0; }
static inline uint32_t k_cycle_get_32(void) { return cycles; }
static inline uint32_t k_cyc_to_us_floor32(uint32_t c) { return c; }
static inline void k_busy_wait(uint32_t us) { cycles += us; }
static inline void k_sched_lock(void) {}
static inline void k_sched_unlock(void) {}
static inline int pwm_set(const struct device *d, unsigned int c, uint32_t period,
			 uint32_t pulse, uint32_t flags) { return 0; }
typedef _Atomic long atomic_t;
static inline long atomic_get(const atomic_t *a) { return atomic_load(a); }
static inline void atomic_inc(atomic_t *a) { atomic_fetch_add(a, 1); }
struct k_spinlock { atomic_bool locked; };
typedef unsigned int k_spinlock_key_t;
static inline k_spinlock_key_t k_spin_lock(struct k_spinlock *lock)
{
	while (atomic_exchange_explicit(&lock->locked, true, memory_order_acquire)) {
		sched_yield();
	}
	return 0;
}
static inline void k_spin_unlock(struct k_spinlock *lock, k_spinlock_key_t key)
{ atomic_store_explicit(&lock->locked, false, memory_order_release); }
#endif
