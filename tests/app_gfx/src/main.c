/*
 * Copyright (c) 2027 Hsiu-Chi Tsai
 * SPDX-License-Identifier: Apache-2.0
 *
 * Checks the bytes gfx.c hands to the display driver, on a display that keeps them.
 */
#define DT_DRV_COMPAT vnd_capture_display

#include <errno.h>
#include <string.h>
#include <zephyr/drivers/display.h>
#include <zephyr/ztest.h>

#include "gfx.h"

#define WIDTH  DT_INST_PROP(0, width)
#define HEIGHT DT_INST_PROP(0, height)

static uint8_t panel[HEIGHT][WIDTH][2];
static enum display_pixel_format format;
static enum display_pixel_format requested;
static unsigned int requests;
static struct display_buffer_descriptor last_desc;
static unsigned int writes;
static int blanking_ret;

static int capture_write(const struct device *dev, const uint16_t x, const uint16_t y,
			 const struct display_buffer_descriptor *desc, const void *buf)
{
	const uint8_t *src = buf;

	ARG_UNUSED(dev);
	zassert_true(x + desc->width <= WIDTH && y + desc->height <= HEIGHT);
	memcpy(&last_desc, desc, sizeof(last_desc));
	writes++;
	for (uint16_t row = 0; row < desc->height; row++) {
		memcpy(panel[y + row][x], &src[row * desc->pitch * 2U], desc->width * 2U);
	}
	return 0;
}

static void capture_get_capabilities(const struct device *dev, struct display_capabilities *caps)
{
	ARG_UNUSED(dev);
	memset(caps, 0, sizeof(*caps));
	caps->x_resolution = WIDTH;
	caps->y_resolution = HEIGHT;
	caps->supported_pixel_formats = format;
	caps->current_pixel_format = format;
}

static int capture_set_pixel_format(const struct device *dev, const enum display_pixel_format fmt)
{
	ARG_UNUSED(dev);
	requested = fmt;
	requests++;
	return -ENOTSUP;
}

static int capture_blanking_off(const struct device *dev)
{
	ARG_UNUSED(dev);
	return blanking_ret;
}

static DEVICE_API(display, capture_api) = {
	.write = capture_write,
	.get_capabilities = capture_get_capabilities,
	.set_pixel_format = capture_set_pixel_format,
	.blanking_off = capture_blanking_off,
};

DEVICE_DT_INST_DEFINE(0, NULL, NULL, NULL, NULL, POST_KERNEL, CONFIG_DISPLAY_INIT_PRIORITY,
		      &capture_api);

static void start(enum display_pixel_format fmt)
{
	format = fmt;
	requests = 0U;
	writes = 0U;
	zassert_true(gfx_init());
}

static void expect_fill(uint16_t color, uint8_t first, uint8_t second)
{
	memset(panel, 0xA5, sizeof(panel));
	gfx_clear(color);
	for (size_t y = 0; y < HEIGHT; y++) {
		for (size_t x = 0; x < WIDTH; x++) {
			zassert_true(panel[y][x][0] == first && panel[y][x][1] == second,
				     "color 0x%04x at %zu,%zu: %02x %02x, expected %02x %02x",
				     color, x, y, panel[y][x][0], panel[y][x][1], first, second);
		}
	}
}

/* The StickS3 panel is set up for this order. */
ZTEST(app_gfx, test_rgb565x_is_high_byte_first)
{
	start(PIXEL_FORMAT_RGB_565X);
	expect_fill(GFX_RED, 0xF8, 0x00);
	expect_fill(GFX_GREEN, 0x07, 0xE0);
	expect_fill(GFX_BLUE, 0x00, 0x1F);
	zassert_equal(requests, 0U);
}

ZTEST(app_gfx, test_rgb565_is_low_byte_first)
{
	start(PIXEL_FORMAT_RGB_565);
	expect_fill(GFX_RED, 0x00, 0xF8);
	expect_fill(GFX_GREEN, 0xE0, 0x07);
	expect_fill(GFX_BLUE, 0x1F, 0x00);
	zassert_equal(requests, 0U);
}

ZTEST(app_gfx, test_other_format_asks_for_rgb565x)
{
	start(PIXEL_FORMAT_RGB_888);
	zassert_equal(requests, 1U);
	zassert_equal(requested, PIXEL_FORMAT_RGB_565X);
	expect_fill(GFX_RED, 0xF8, 0x00);
}

/* Text goes through its own buffer, so check it apart from the fills. */
ZTEST(app_gfx, test_text_uses_the_same_order)
{
	static const uint8_t red[] = {0xF8, 0x00};
	static const uint8_t blue[] = {0x00, 0x1F};
	unsigned int fg = 0U;
	unsigned int bg = 0U;

	start(PIXEL_FORMAT_RGB_565X);
	gfx_draw_char(0, 0, GFX_RED, GFX_BLUE, 'S');
	for (size_t y = 0; y < gfx_font_h(); y++) {
		for (size_t x = 0; x < gfx_font_w(); x++) {
			if (memcmp(panel[y][x], red, sizeof(red)) == 0) {
				fg++;
			} else {
				zassert_mem_equal(panel[y][x], blue, sizeof(blue));
				bg++;
			}
		}
	}
	zassert_true(fg > 0U && bg > 0U);
}

/* Look at the byte: a bool that was never set can hold more than 0 or 1. */
static uint8_t frame_incomplete_byte(void)
{
	uint8_t value;

	BUILD_ASSERT(sizeof(value) == sizeof(last_desc.frame_incomplete));
	memcpy(&value, &last_desc.frame_incomplete, sizeof(value));
	return value;
}

/* Some display drivers hold the frame back while frame_incomplete is set. */
ZTEST(app_gfx, test_writes_complete_the_frame)
{
	start(PIXEL_FORMAT_RGB_565X);
	gfx_fill_rect(WIDTH - 1, HEIGHT - 1, 3, 4, GFX_RED);
	zassert_equal(writes, 1U);
	zassert_equal(frame_incomplete_byte(), 0U);
	gfx_draw_char(0, 0, GFX_RED, GFX_BLUE, 'A');
	zassert_equal(writes, 2U);
	zassert_equal(frame_incomplete_byte(), 0U);
}

ZTEST(app_gfx, test_unblank_error_keeps_drawing_off)
{
	start(PIXEL_FORMAT_RGB_565X);
	blanking_ret = -EIO;
	zassert_false(gfx_init());
	zassert_false(gfx_ready());
	gfx_fill_rect(0, 0, 1, 1, GFX_RED);
	gfx_draw_char(0, 0, GFX_RED, GFX_BLUE, 'A');
	zassert_equal(writes, 0U);

	blanking_ret = 0;
	zassert_true(gfx_init());
	gfx_fill_rect(0, 0, 1, 1, GFX_RED);
	zassert_equal(writes, 1U);
}

/* display_blanking_off() returns this for a driver that has no blanking control. */
ZTEST(app_gfx, test_display_without_blanking_is_ready)
{
	blanking_ret = -ENOSYS;
	start(PIXEL_FORMAT_RGB_565X);
	zassert_true(gfx_ready());
	gfx_fill_rect(0, 0, 1, 1, GFX_RED);
	zassert_equal(writes, 1U);
}

/* The pinned ST7789V driver sends the padding of a row as pixels. */
ZTEST(app_gfx, test_clipped_glyph_has_no_padding)
{
	static const struct {
		uint16_t x, y, width, height;
	} cases[] = {
		{WIDTH - 5, 0, 5, 16},
		{0, HEIGHT - 5, 10, 5},
		{WIDTH - 5, HEIGHT - 5, 5, 5},
		{WIDTH - 1, 0, 1, 16},
	};

	start(PIXEL_FORMAT_RGB_565X);
	/* The whole glyph, away from the edges, is the reference. */
	gfx_draw_char(20, 20, GFX_RED, GFX_BLUE, 'A');
	zassert_equal(last_desc.pitch, gfx_font_w());
	for (size_t i = 0; i < ARRAY_SIZE(cases); i++) {
		gfx_draw_char(cases[i].x, cases[i].y, GFX_RED, GFX_BLUE, 'A');
		zassert_equal(last_desc.width, cases[i].width);
		zassert_equal(last_desc.height, cases[i].height);
		zassert_equal(last_desc.pitch, cases[i].width);
		zassert_equal(last_desc.buf_size, cases[i].width * cases[i].height * 2U);
		for (uint16_t row = 0; row < cases[i].height; row++) {
			zassert_mem_equal(panel[cases[i].y + row][cases[i].x],
					  panel[20 + row][20], cases[i].width * 2U,
					  "case %zu row %u", i, row);
		}
	}
}

static void before(void *fixture)
{
	ARG_UNUSED(fixture);
	blanking_ret = 0;
}

ZTEST_SUITE(app_gfx, NULL, NULL, before, NULL, NULL);
