/* Copyright (c) 2026 Hsiu-Chi Tsai
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef M5STICKS3_IR_PULSES_H
#define M5STICKS3_IR_PULSES_H

#include <stdbool.h>
#include "nec.h"

#define IR_NEC_PULSES (NEC_FRAME_EVENTS * 2U + 1U)

struct ir_pulse {
	uint32_t duration_us;
	uint8_t level;
};

/* Encode carrier-enable pulses: active high, idle low. Returns zero on error. */
size_t ir_nec_encode_pulses(uint8_t addr, uint8_t cmd, struct ir_pulse *out, size_t capacity);

/* Decode the receiver's demodulated, active-low envelope. */
enum nec_decode_status ir_nec_decode_pulses(const struct ir_pulse *pulses, size_t count,
					  struct nec_frame *out);

#endif /* M5STICKS3_IR_PULSES_H */
