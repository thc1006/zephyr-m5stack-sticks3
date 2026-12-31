/* SPDX-License-Identifier: Apache-2.0 */
#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "fakes.h"
#define main app_main
#include "app/src/main.c"
#undef main

static jmp_buf loop_end;
static char output[2048];
static size_t output_len;
static struct app_status sample;
void status_init(void) {}
void ui_init(void) {}
void status_sample(struct app_status *s) { *s = sample; }
void ui_render(enum app_page page, const struct app_status *s) {}

int printk(const char *format, ...)
{
	va_list ap;
	int n;

	va_start(ap, format);
	n = vsnprintf(output + output_len, sizeof(output) - output_len, format, ap);
	va_end(ap);
	assert(n >= 0 && (size_t)n < sizeof(output) - output_len);
	output_len += (size_t)n;
	return n;
}

int k_sem_take(int *sem, uint32_t ms)
{
	assert(ms == 1000);
	longjmp(loop_end, 1);
}

static void run_tick(void)
{
	if (setjmp(loop_end) == 0) {
		app_main();
	}
}

int main(void)
{
	static const struct {
		struct sensor_value value;
		const char *text;
	} cases[] = {
		{{0, 0}, "0.000000"},
		{{0, -1}, "-0.000001"},
		{{0, -500000}, "-0.500000"},
		{{0, -999999}, "-0.999999"},
		{{0, 999999}, "0.999999"},
		{{-1, -250000}, "-1.250000"},
		{{1, 250000}, "1.250000"},
		{{-20, 0}, "-20.000000"},
	};
	int failures = 0;

	for (size_t i = 0; i < ARRAY_SIZE(cases); i++) {
		char expected[128];

		for (size_t j = 0; j < 3; j++) {
			sample.accel[j] = cases[i].value;
		}
		output_len = 0;
		output[0] = '\0';
		run_tick();
		snprintf(expected, sizeof(expected), "accel=[%s %s %s]",
			 cases[i].text, cases[i].text, cases[i].text);
		if (strstr(output, expected) == NULL) {
			fprintf(stderr, "missing %s in %s", expected, output);
			failures++;
		}
	}
	printf("heartbeat: 8 signed-value cases, %d failures\n", failures);
	return failures != 0;
}
