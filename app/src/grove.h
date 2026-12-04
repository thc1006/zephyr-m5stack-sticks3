/* Copyright (c) 2026 Hsiu-Chi Tsai
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef M5STICKS3_GROVE_H
#define M5STICKS3_GROVE_H

#include <stdbool.h>
#include <stdint.h>

#define GROVE_MAX_ADDRESSES 112

struct grove_result {
	bool scanning;
	uint8_t count;
	uint8_t probed;
	uint8_t addresses[GROVE_MAX_ADDRESSES];
	int error;
};

/* Request one address-only scan; -EBUSY leaves the in-flight scan unchanged. */
int grove_scan_start(void);

/* Copy a complete snapshot without waiting for any I2C transfer. Thread context. */
void grove_snapshot(struct grove_result *result);

#endif /* M5STICKS3_GROVE_H */
