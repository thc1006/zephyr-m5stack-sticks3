/* Copyright (c) 2026 Hsiu-Chi Tsai
 * SPDX-License-Identifier: Apache-2.0
 */
#include <string.h>
#include <zephyr/ztest.h>
#include "ir_pulses.h"

static struct ir_pulse pulses[IR_NEC_PULSES + 2U];

static void receiver_frame(uint8_t addr, uint8_t cmd)
{
	zassert_equal(ir_nec_encode_pulses(addr, cmd, pulses, ARRAY_SIZE(pulses)), IR_NEC_PULSES);
	for (size_t i = 0U; i < IR_NEC_PULSES; i++) {
		pulses[i].level ^= 1U;
	}
}

ZTEST(ir_pulses, test_all_addresses_round_trip)
{
	for (uint32_t addr = 0U; addr <= UINT8_MAX; addr++) {
		struct nec_frame frame;

		receiver_frame(addr, UINT8_MAX - addr);
		zassert_equal(ir_nec_decode_pulses(pulses, IR_NEC_PULSES, &frame), NEC_DECODE_OK);
		zassert_equal(frame.addr, addr);
		zassert_equal(frame.cmd, UINT8_MAX - addr);
	}
}

ZTEST(ir_pulses, test_tx_levels_and_timings)
{
	zassert_equal(ir_nec_encode_pulses(0x04, 0x1B, pulses, ARRAY_SIZE(pulses)), IR_NEC_PULSES);
	zassert_equal(pulses[0].duration_us, 9000U);
	zassert_equal(pulses[1].duration_us, 4500U);
	for (size_t i = 0U; i < IR_NEC_PULSES; i++) {
		zassert_equal(pulses[i].level, (i % 2U) == 0U ? 1U : 0U);
	}
	zassert_equal(pulses[IR_NEC_PULSES - 1U].duration_us, 560U);
}

ZTEST(ir_pulses, test_leading_and_trailing_idle)
{
	struct nec_frame frame;

	receiver_frame(0x19, 0x31);
	memmove(pulses + 1, pulses, IR_NEC_PULSES * sizeof(pulses[0]));
	pulses[0] = (struct ir_pulse){1000U, 1U};
	pulses[IR_NEC_PULSES + 1U] = (struct ir_pulse){12000U, 1U};
	zassert_equal(ir_nec_decode_pulses(pulses, ARRAY_SIZE(pulses), &frame), NEC_DECODE_OK);
	zassert_equal(frame.addr, 0x19);
	zassert_equal(frame.cmd, 0x31);
}

ZTEST(ir_pulses, test_repeat_preserves_last_frame)
{
	struct nec_frame frame = {0xA5, 0x5A};
	const struct ir_pulse repeat[] = {{9000U, 0U}, {2250U, 1U}, {560U, 0U}};

	zassert_equal(ir_nec_decode_pulses(repeat, ARRAY_SIZE(repeat), &frame), NEC_DECODE_REPEAT);
	zassert_equal(frame.addr, 0xA5);
	zassert_equal(frame.cmd, 0x5A);
	zassert_equal(ir_nec_decode_pulses(repeat, 2U, &frame), NEC_DECODE_TRUNCATED);
}

ZTEST(ir_pulses, test_every_truncation_rejected)
{
	struct nec_frame frame = {0xA5, 0x5A};

	receiver_frame(1U, 2U);
	for (size_t count = 0U; count < IR_NEC_PULSES; count++) {
		zassert_not_equal(ir_nec_decode_pulses(pulses, count, &frame), NEC_DECODE_OK);
		zassert_equal(frame.addr, 0xA5);
		zassert_equal(frame.cmd, 0x5A);
	}
}

ZTEST(ir_pulses, test_invalid_levels_and_durations)
{
	struct nec_frame frame = {0xA5, 0x5A};

	receiver_frame(1U, 2U);
	pulses[10].level = 2U;
	zassert_equal(ir_nec_decode_pulses(pulses, IR_NEC_PULSES, &frame), NEC_DECODE_BAD_BIT);
	receiver_frame(1U, 2U);
	pulses[10].duration_us = 0U;
	zassert_equal(ir_nec_decode_pulses(pulses, IR_NEC_PULSES, &frame), NEC_DECODE_BAD_BIT);
	receiver_frame(1U, 2U);
	pulses[10].duration_us = UINT16_MAX + 1U;
	zassert_equal(ir_nec_decode_pulses(pulses, IR_NEC_PULSES, &frame), NEC_DECODE_BAD_BIT);
	zassert_equal(frame.addr, 0xA5);
	zassert_equal(frame.cmd, 0x5A);
}

ZTEST(ir_pulses, test_bad_stop_and_checksum)
{
	struct nec_frame frame = {0xA5, 0x5A};

	receiver_frame(1U, 2U);
	pulses[IR_NEC_PULSES - 1U].duration_us = 2000U;
	zassert_equal(ir_nec_decode_pulses(pulses, IR_NEC_PULSES, &frame), NEC_DECODE_BAD_BIT);
	receiver_frame(1U, 2U);
	pulses[19].duration_us = pulses[19].duration_us == 560U ? 1690U : 560U;
	zassert_equal(ir_nec_decode_pulses(pulses, IR_NEC_PULSES, &frame), NEC_DECODE_BAD_CHECKSUM);
	zassert_equal(frame.addr, 0xA5);
	zassert_equal(frame.cmd, 0x5A);
}

ZTEST(ir_pulses, test_output_capacity_is_checked_before_writing)
{
	pulses[0] = (struct ir_pulse){123U, 1U};
	zassert_equal(ir_nec_encode_pulses(1U, 2U, pulses, IR_NEC_PULSES - 1U), 0U);
	zassert_equal(pulses[0].duration_us, 123U);
	zassert_equal(ir_nec_encode_pulses(1U, 2U, NULL, IR_NEC_PULSES), 0U);
}

ZTEST_SUITE(ir_pulses, NULL, NULL, NULL, NULL, NULL);
