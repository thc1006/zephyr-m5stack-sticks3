/* SPDX-License-Identifier: Apache-2.0 */
#include <stdio.h>
#include <string.h>
#include "fakes.h"
#include "app/src/ir.c"

static void pair(uint16_t mark_us, uint16_t space_us)
{
	assert(interrupt_mode == GPIO_INT_EDGE_BOTH);
	cycles += mark_us;
	level = 1;
	callback->handler(&fake_device, callback, 1U);
	cycles += space_us;
	level = 0;
	callback->handler(&fake_device, callback, 1U);
}

static void frame(uint8_t addr, uint8_t cmd, bool valid)
{
	uint32_t wire = nec_encode(addr, cmd);

	if (!valid) {
		wire ^= BIT(8); /* Break the address complement. */
	}
	pair(9000, 4500);
	for (unsigned int bit = 0; bit < 32; bit++) {
		pair(560, (wire & BIT(bit)) != 0 ? 1690 : 560);
	}
}

#if !HOST_NO_RX
static atomic_bool threads_start;
static atomic_uint mixed_frames;

static void *publish_frames(void *unused)
{
	while (!atomic_load(&threads_start)) {
		sched_yield();
	}
	for (unsigned int i = 0; i < 50000; i++) {
		frame((i & 1U) ? 0x55 : 0xaa, (i & 1U) ? 0xaa : 0x55, true);
	}
	return NULL;
}

static void *read_frames(void *unused)
{
	while (!atomic_load(&threads_start)) {
		sched_yield();
	}
	for (unsigned int i = 0; i < 100000; i++) {
		uint8_t addr, cmd;

		if (!ir_rx_last(&addr, &cmd) ||
		    !((addr == 0x55 && cmd == 0xaa) ||
		      (addr == 0xaa && cmd == 0x55))) {
			atomic_fetch_add(&mixed_frames, 1);
		}
		(void)ir_rx_count();
		(void)ir_rx_edges();
	}
	return NULL;
}

static void concurrent_frames(void)
{
	pthread_t writer, readers[2];

	frame(0x55, 0xaa, true);
	assert(pthread_create(&writer, NULL, publish_frames, NULL) == 0);
	for (size_t i = 0; i < 2; i++) {
		assert(pthread_create(&readers[i], NULL, read_frames, NULL) == 0);
	}
	atomic_store(&threads_start, true);
	assert(pthread_join(writer, NULL) == 0);
	for (size_t i = 0; i < 2; i++) {
		assert(pthread_join(readers[i], NULL) == 0);
	}
	assert(atomic_load(&mixed_frames) == 0);
	assert(ir_rx_count() == 50001);
	assert(ir_rx_edges() == 50001U * 66U);
}
#endif

int main(int argc, char **argv)
{
	uint8_t addr = 0xa5, cmd = 0x5a;
	const char *name = argc > 1 ? argv[1] : "frame";

	assert(ir_init() == 0);
#if HOST_NO_RX
	assert(!ir_rx_last(&addr, &cmd));
	assert(ir_rx_count() == 0 && ir_rx_edges() == 0);
	puts("ir: no RX devicetree property");
	return 0;
#else
	assert(!ir_rx_last(&addr, &cmd));
	assert(addr == 0xa5 && cmd == 0x5a);
	if (strcmp(name, "repeat") == 0) {
		pair(9000, 2250);
		assert(ir_rx_count() == 0);
		assert(!ir_rx_last(&addr, &cmd));
		assert(addr == 0xa5 && cmd == 0x5a);
	} else if (strcmp(name, "invalid") == 0) {
		frame(0x12, 0x34, false);
		pair(9000, 2250);
		assert(ir_rx_count() == 0);
		assert(!ir_rx_last(&addr, &cmd));
	} else if (strcmp(name, "frame") == 0) {
		frame(0x12, 0x34, true);
		assert(ir_rx_count() == 1 && ir_rx_edges() == 66);
		pair(9000, 2250);
		assert(ir_rx_count() == 2);
		frame(0xab, 0xcd, false);
		assert(ir_rx_count() == 2);
		assert(ir_rx_last(&addr, &cmd) && addr == 0x12 && cmd == 0x34);
		assert(ir_rx_last(NULL, &cmd) && ir_rx_last(&addr, NULL));
	} else if (strcmp(name, "wrap") == 0) {
		frame(0xab, 0xcd, true);
		rx_count = UINT32_MAX; /* Seed the boundary without billions of frames. */
		pair(9000, 2250);
		assert(ir_rx_count() == 0);
		assert(ir_rx_last(&addr, &cmd) && addr == 0xab && cmd == 0xcd);
		pair(9000, 2250);
		assert(ir_rx_count() == 1);
	} else if (strcmp(name, "resume") == 0) {
		frame(0x12, 0x34, true);
		pair(9000, 4500);
		pair(560, 560); /* Discard an incomplete frame across a TX burst. */
		ir_tx_nec(0x44, 0x55);
		assert(ir_tx_count() == 1);
		pair(9000, 2250);
		assert(ir_rx_count() == 2);
		assert(ir_rx_last(&addr, &cmd) && addr == 0x12 && cmd == 0x34);
	} else if (strcmp(name, "concurrent") == 0) {
		concurrent_frames();
	} else {
		return 2;
	}
	printf("ir: %s passed\n", name);
	return 0;
#endif
}
