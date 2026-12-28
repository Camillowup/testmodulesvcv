/* SPDX-License-Identifier: GPL-3.0-only
 * GENRA PLAY on the Polyend Play (Rev 1, MK66), over libplay (MIT). The simulator runs the same file. */
#include "card.h"
#include "mk66_regs.h"
#include "eve.h"
#include "hal_keypad.h"
#include "hal_buttons_mux.h"
#include "hal_encoder.h"
#include "hal_knobs15.h"
#include "hal_leds.h"
#include "../core/plat.h"
#include <string.h>
#ifdef SIM_BUILD
#include "sim.h"
/* what the simulator does not have */
#define hal_ws2812_busy() 0
#endif

/* ---- memory */
#ifdef SIM_BUILD
#define FASTN 131072
#else
#define FASTN 57344
#endif
#define APPN 4194304
#define POOLN 13759200
static uint8_t fastMem[FASTN] __attribute__((aligned(32)));
static uint8_t appMem[APPN] __attribute__((section(".sdram_bss"), aligned(32)));
static int16_t poolMem[POOLN] __attribute__((section(".sdram_pool"), aligned(32)));

/* ---- drawing: rectangles share their state, so a page fits the chip's list */
extern const uint8_t font_s_start[], font_s_end[], font_m_start[], font_m_end[], font_l_start[], font_l_end[], font_xl_start[], font_xl_end[], font_xs_start[], font_xs_end[];
static const struct { const uint8_t *a, *b; uint32_t at; } FONTS[5] = {
	{ font_s_start, font_s_end, 0x00000 }, { font_m_start, font_m_end, 0x08000 }, { font_l_start, font_l_end, 0x10000 }, { font_xl_start, font_xl_end, 0x20000 }, { font_xs_start, font_xs_end, 0x30000 } };
#define MAXW 2040                 /* the chip holds 2048 */
static uint32_t list[2052];
static int words, prim;           /* prim: 1 rectangles, 2 text, 0 nothing begun */
static uint32_t col;
static void w_(uint32_t v) { if (words <= 2048) list[words++] = v; }
static void colour(uint32_t c) { c &= 0xFFFFFFu; if (c != col) { w_(0x04000000u | c); col = c; } }
static uint32_t v2(int x, int y) { return 0x40000000u | ((uint32_t)(x & 0x7FFF) << 15) | (uint32_t)(y & 0x7FFF); }
void pl_rect(int x, int y, int w, int h, uint32_t c)
{
	if (x < 0) w += x, x = 0;
	if (y < 0) h += y, y = 0;
	if (x + w > 320) w = 320 - x;
	if (y + h > 240) h = 240 - y;
	if (w <= 0 || h <= 0 || words > MAXW - 6) return;
	colour(c);
	if (prim != 1) { w_(0x0E000008u); w_(0x1F000009u); prim = 1; }
	w_(v2(x * 16, y * 16));
	w_(v2((x + w - 1) * 16, (y + h - 1) * 16));
}
void pl_line(int x0, int y0, int x1, int y1, int w16, uint32_t c)
{
	if (words > MAXW - 6) return;
	colour(c);
	w_(0x0E000000u | (uint32_t)(w16 / 2));
	w_(0x1F000003u);
	w_(v2(x0 * 16, y0 * 16));
	w_(v2(x1 * 16, y1 * 16));
	prim = 0;
}
void pl_text(int x, int y, int f, uint32_t c, int al, const char *s)
{
	const uint8_t *F = FONTS[f].a;
	int first = f == 3 ? 48 : 32, last = f == 3 ? 57 : 126, n = 0, w = 0;
	for (; s[n] && n < 48; n++) {
		int k = (uint8_t)s[n];
		w += F[k < first || k > last ? '0' : k];
	}
	if (!n || words + n > MAXW - 3) return;
	if (al == 1) x -= w / 2; else if (al == 2) x -= w;
	if (x + w > 320) x = 320 - w;
	if (x < 0) x = 0;
	colour(c);
	if (prim != 2) { w_(0x1F000001u); prim = 2; }
	for (int i = 0; i < n; i++) {
		int k = (uint8_t)s[i];
		if (k < first || k > last) k = f == 3 ? '0' : '-';
		if (k != ' ' && x < 320) w_(0x80000000u | (uint32_t)x << 21 | (uint32_t)(y & 511) << 12 | (uint32_t)(1 + f) << 7 | (uint32_t)(k - first));
		x += F[k];
	}
}
static int fontsUp;
static void fonts(void)
{
	fontsUp = 1;
	for (int i = 0; i < 5; i++)
		if (eve_put(FONTS[i].at, FONTS[i].a, (uint32_t)(FONTS[i].b - FONTS[i].a)) != 0) fontsUp = 0;
}
static uint32_t le(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
int genra_words;                  /* the longest list so far (tests) */
static void frame(void)
{
	words = 1, prim = 0, col = 0xFFFFFFu;
	w_(0x02000000u | 0x0a0b0eu);
	w_(0x26000007u);
	for (int i = 0; i < 5; i++) { /* each font's glyphs as the cells of a bitmap */
		const uint8_t *F = FONTS[i].a;
		uint32_t st = le(F + 0x84), w = le(F + 0x88), h = le(F + 0x8C);
		w_(0x05000000u | (uint32_t)(1 + i));
		w_(0x01000000u | (FONTS[i].at + 0x94u));
		w_(0x07000000u | 2u << 19 | st << 9 | h);
		w_(0x08000000u | w << 9 | h);
	}
	genra_draw();
	w_(0);
	if (words > genra_words) genra_words = words;
	(void)eve_list(list, words);
}

/* ---- knobs: a lone step is noise (the wake filter's idea is Moth's, MIT) */
static struct { uint32_t last, first; int8_t dir, pend, pendDir, awake; } wk[15];
static int wake(int k, int d, uint32_t now)
{
	int dir = d > 0 ? 1 : d < 0 ? -1 : 0, m = d < 0 ? -d : d;
	if (wk[k].awake && now - wk[k].last > 1200u) wk[k].awake = 0;
	if (wk[k].awake) {
		if (!dir || (dir != wk[k].dir && m < 2 && now - wk[k].last < 60u)) return 0;
		wk[k].dir = (int8_t)dir, wk[k].last = now;
		return d;
	}
	if (wk[k].pend && now - wk[k].first > 250u) wk[k].pend = 0;
	if (!dir) return 0;
	if (m >= 2 || (wk[k].pend && wk[k].pendDir == dir)) {
		d += wk[k].pend ? dir : 0;
		wk[k].awake = 1, wk[k].dir = (int8_t)dir, wk[k].last = now, wk[k].pend = 0;
		return d;
	}
	wk[k].pend = 1, wk[k].pendDir = (int8_t)dir, wk[k].first = now;
	return 0;
}
static void knobs(uint32_t now)
{
	for (int k = 0; k < 15; k++) {
		int d;
#ifdef SIM_BUILD
		static int was[15], prim_[15];
		int v = sim_knob_get(k);
		if (!prim_[k]) prim_[k] = 1, was[k] = v;
		d = (v - was[k]) / 40, was[k] += d * 40;
#else
		d = hal_knobs15_take_delta(hal_knobs15_slot(k));
#endif
		d = wake(k, d, now);
		if (d) genra_knob(k, d);
	}
}
static void buttons(int id, int down)
{
	static const uint8_t KEYS[5] = { 8, 11, 15, 16, 17 }, RIGHT[6] = { 9, 10, 12, 13, 19, 18 };
	if (id == 14) { genra_push(down); return; }
	for (int i = 0; i < 5; i++) if (id == KEYS[i]) genra_key(i, down);
	for (int i = 0; i < 6; i++) if (id == RIGHT[i]) genra_button(i, down);
}
static void priorities(void)
{
#ifndef SIM_BUILD
	volatile uint8_t *ip = (volatile uint8_t *)0xE000E400u;
	(*(volatile uint32_t *)0xE000EF3Cu) |= (1u << 24) | (1u << 25); /* interrupts flush denormals too */
	ip[1] = 0x60, ip[53] = 0x70, ip[63] = 0x80, ip[66] = 0x40;
	SystemControl->SCB_SHPR3 = (SystemControl->SCB_SHPR3 & 0x00FFFFFFu) | (0x20u << 24);
#endif
}

/* what the eye sees is not what the lamp gets; never more than half, 320 of them hang on the USB */
static uint8_t lamp(uint8_t v) { uint32_t o = (uint32_t)v * v * 120u / 65025u; return (uint8_t)(o ? o : v > 9); }

int main(void)
{
	static uint8_t rgb[8][20][3];
	pl_mem m = { fastMem, appMem, poolMem, POOLN };
	uint32_t tLed = 0, tDraw = 0, tLoad = 0, tDisp = 0;
	uint32_t tests = 0;
	int enc, tries = 0;
#ifndef SIM_BUILD
	{ uint32_t v; __asm volatile("vmrs %0, fpscr" : "=r"(v)); v |= (1u << 24) | (1u << 25); __asm volatile("vmsr fpscr, %0" : : "r"(v)); }
#endif
	hal_leds_init();
	hal_leds_clear();
	hal_leds_show();
	hal_display_init();
	(void)eve_start(&tests);
#ifndef SIM_BUILD
	/* What the display does with each way, to be seen: red, green, yellow. The first pads tell what was read back:
	 * the chip answers, then the three ways; green well, red not. */
	hal_leds_brightness(255);
	for (int i = 0; i < 4; i++) hal_leds_set_pad(0, i, tests >> i & 1 ? 0 : 90, tests >> i & 1 ? 90 : 0, 0);
	hal_leds_show();
	for (int i = 0; i < 3; i++) {
		static const uint32_t C[3] = { 0xE00000u, 0x00C000u, 0xE0C000u };
		uint32_t t = hal_millis();
		eve_colour(i, C[i]);
		while (hal_millis() - t < 1500u) hal_usb_poll();
	}
#endif
	if (genra_fast_size() > sizeof fastMem || genra_app_size() > sizeof appMem || genra_pool_size() > POOLN) {
		for (;;) hal_usb_poll();
	}
	fonts();
	hal_leds_brightness(255); /* lamp() sees to it */
	hal_keypad_init();
	hal_buttons_mux_init();
	hal_encoder_init();
	hal_knobs15_init();
	hal_systick_init();
	(void)card_mount();
#ifdef SIM_BUILD
	genra_init(&m, 1);
#else
	genra_init(&m, HAL_DWT_CYCCNT ^ hal_millis());
#endif
	priorities();
	hal_audio_start(genra_audio);
	priorities();
	hal_audio_amp(1);
	enc = hal_encoder_detents();
	for (;;) {
		uint32_t now = hal_millis();
		hal_event ev;
		hal_usb_poll();
		(void)hal_keypad_poll();
		while (hal_input_poll(&ev)) {
			if (ev.type == HAL_EV_PAD) genra_pad(ev.id / 20, ev.id % 20, ev.value != 0);
			else if (ev.type == HAL_EV_BUTTON) buttons(ev.id, ev.value != 0);
		}
		knobs(now);
		(void)hal_encoder_poll();
		{ int e = hal_encoder_detents(); if (e != enc) genra_encoder(e - enc), enc = e; }
		genra_poll();
		if (now - tLed >= 25u && !hal_ws2812_busy()) {
			tLed = now;
			genra_leds(rgb);
			for (int r = 0; r < 8; r++)
				for (int c = 0; c < 20; c++) hal_leds_set_pad(r, c, lamp(rgb[r][c][0]), lamp(rgb[r][c][1]), lamp(rgb[r][c][2]));
			hal_leds_show();
		}
		if (now - tDraw >= 60u && genra_dirty()) { tDraw = now; frame(); }
		if (now - tLoad >= 200u) { tLoad = now; genra_load((int)(hal_audio_load_avg() / 100u)); }
		if (now - tDisp >= 1000u) { 
			tDisp = now;
			if (!fontsUp && tries++ < 2) fonts();
			genra_note((int)tests, fontsUp, eve_speed);
		}
	}
}
