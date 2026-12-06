/* Copyright (c) 2026 Hsiu-Chi Tsai
 * SPDX-License-Identifier: Apache-2.0
 */
#include "ir_pulses.h"

size_t ir_nec_encode_pulses(uint8_t addr, uint8_t cmd, struct ir_pulse *out, size_t capacity)
{
	uint32_t bits = nec_encode(addr, cmd);

	if (out == NULL || capacity < IR_NEC_PULSES) {
		return 0U;
	}
	out[0] = (struct ir_pulse){NEC_LEADER_MARK_US, 1U};
	out[1] = (struct ir_pulse){NEC_LEADER_SPACE_US, 0U};
	for (size_t i = 0U; i < 32U; i++) {
		out[2U + i * 2U] = (struct ir_pulse){NEC_BIT_MARK_US, 1U};
		out[3U + i * 2U] = (struct ir_pulse){
			(bits & (1U << i)) != 0U ? NEC_ONE_SPACE_US : NEC_ZERO_SPACE_US, 0U};
	}
	out[IR_NEC_PULSES - 1U] = (struct ir_pulse){NEC_STOP_MARK_US, 1U};
	return IR_NEC_PULSES;
}

static bool valid_pulse(const struct ir_pulse *pulse, uint8_t level)
{
	return pulse->level == level && pulse->duration_us > 0U &&
	       pulse->duration_us <= UINT16_MAX;
}

enum nec_decode_status ir_nec_decode_pulses(const struct ir_pulse *pulses, size_t count,
					  struct nec_frame *out)
{
	struct nec_event events[NEC_FRAME_EVENTS];
	bool repeat;
	size_t pairs;
	size_t expected;

	if (pulses == NULL || count == 0U) {
		return NEC_DECODE_NO_LEADER;
	}
	/* Capture may begin in the receiver's high idle level. */
	if (pulses[0].level == 1U) {
		if (!valid_pulse(&pulses[0], 1U)) {
			return NEC_DECODE_BAD_BIT;
		}
		pulses++;
		count--;
	}
	if (count < 3U) {
		return NEC_DECODE_TRUNCATED;
	}
	if (!valid_pulse(&pulses[0], 0U) || !valid_pulse(&pulses[1], 1U)) {
		return NEC_DECODE_BAD_BIT;
	}
	repeat = pulses[1].duration_us >= 1800U && pulses[1].duration_us <= 2700U;
	pairs = repeat ? 1U : NEC_FRAME_EVENTS;
	expected = pairs * 2U + 1U;
	if (count < expected) {
		return NEC_DECODE_TRUNCATED;
	}
	if (count > expected + 1U ||
	    (count == expected + 1U && !valid_pulse(&pulses[expected], 1U))) {
		return NEC_DECODE_BAD_BIT;
	}
	for (size_t i = 0U; i < pairs; i++) {
		if (!valid_pulse(&pulses[i * 2U], 0U) ||
		    !valid_pulse(&pulses[i * 2U + 1U], 1U)) {
			return NEC_DECODE_BAD_BIT;
		}
		events[i].mark_us = pulses[i * 2U].duration_us;
		events[i].space_us = pulses[i * 2U + 1U].duration_us;
	}
	if (!valid_pulse(&pulses[expected - 1U], 0U) ||
	    pulses[expected - 1U].duration_us < 200U ||
	    pulses[expected - 1U].duration_us > 900U) {
		return NEC_DECODE_BAD_BIT;
	}
	return nec_decode(events, pairs, out);
}
