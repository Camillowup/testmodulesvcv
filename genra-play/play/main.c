/* SPDX-License-Identifier: GPL-3.0-only
 * GENRA PLAY on the Polyend Play (Rev 1, MK66), over libplay (MIT). The simulator runs the same file. */
#include "card.h"
#include "mk66_regs.h"
#include "hal_eve_cmd.h"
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
#define eve_cmd_idle() 1
#define hal_ws2812_busy() 0
#define hal_display_check() 1
#define hal_display_recover() 0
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
static int prim;          /* 1 rectangles, 0 nothing */
static uint32_t col = ~0u;
static int words;         /* of the display list, about */
static void colour(uint32_t c) { if (c != col) { eve_cmdb_word(0x04000000u | (c & 0xFFFFFFu)); col = c; words++; } }
static uint32_t v2(int x, int y) { return 0x40000000u | ((uint32_t)(x & 0x7FFF) << 15) | (uint32_t)(y & 0x7FFF); }
void pl_rect(int x, int y, int w, int h, uint32_t c)
{
	if (x < 0) w += x, x = 0;
	if (y < 0) h += y, y = 0;
	if (x + w > 320) w = 320 - x;
	if (y + h > 240) h = 240 - y;
	if (w <= 0 || h <= 0 || words > 1960) return;
	colour(c);
	if (prim != 1) { eve_cmdb_word(0x0E000008u); eve_cmdb_word(0x1F000009u); prim = 1; words += 2; }
	eve_cmdb_word(v2(x * 16, y * 16));
	eve_cmdb_word(v2((x + w - 1) * 16, (y + h - 1) * 16));
	words += 2;
}
void pl_line(int x0, int y0, int x1, int y1, int w16, uint32_t c)
{
	if (words > 1960) return;
	colour(c);
	eve_cmdb_word(0x0E000000u | (uint32_t)(w16 / 2));
	eve_cmdb_word(0x1F000003u);
	eve_cmdb_word(v2(x0 * 16, y0 * 16));
	eve_cmdb_word(v2(x1 * 16, y1 * 16));
	prim = 0, words += 4;
}
void pl_text(int x, int y, int f, uint32_t c, int al, const char *s)
{
	char b[52];
	int n = 0, w = 0;
	for (; s[n] && n < 48; n++) {
		b[n] = (s[n] >= 32 && s[n] < 127) ? s[n] : '-';
		w += FONTS[f].a[(int)b[n]];
	}
	b[n] = 0;
	if (!n || words + n > 2000) return;
	if (al == 1) x -= w / 2; else if (al == 2) x -= w;
	if (x + w > 320) x = 320 - w;
	if (x < 0) x = 0;
	colour(c);
	eve_cmdb_word(0xFFFFFF0Cu);
	eve_cmdb_word((uint32_t)(uint16_t)y << 16 | (uint16_t)x);
	eve_cmdb_word((uint32_t)(1 + f));
	eve_cmdb_str(b);
	prim = 0, words += n + 6;
}
static int fontsUp;
static void fonts(void)
{
	fontsUp = 1;
	for (int i = 0; i < 5; i++) {
		int rc = -1;
		for (int k = 0; k < 3 && rc != 0; k++)
			rc = hal_display_upload_ramg(FONTS[i].at, FONTS[i].a, (uint32_t)(FONTS[i].b - FONTS[i].a));
		if (rc != 0) fontsUp = 0;
	}
}
int genra_words;                  /* the longest list so far (tests) */
static void frame(void)
{
	if (eve_cmd_idle() == 0 || eve_cmdb_begin() != 0) return;
	eve_cmdb_word(0xFFFFFF00u);
	eve_cmdb_word(0x02000000u | 0x0a0b0eu);
	eve_cmdb_word(0x26000007u);
	prim = 0, col = ~0u, words = 3;
	for (int i = 0; i < 5; i++) {
		eve_cmdb_word(0xFFFFFF3Bu);
		eve_cmdb_word((uint32_t)(1 + i));
		eve_cmdb_word(FONTS[i].at);
		eve_cmdb_word(i == 3 ? 48 : 32);
		words += 5;
	}
	genra_draw();
	if (words > genra_words) genra_words = words;
	eve_cmdb_word(0);
	eve_cmdb_word(0xFFFFFF01u);
	(void)eve_cmdb_end();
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
	int enc, bad = 0;
#ifndef SIM_BUILD
	{ uint32_t v; __asm volatile("vmrs %0, fpscr" : "=r"(v)); v |= (1u << 24) | (1u << 25); __asm volatile("vmsr fpscr, %0" : : "r"(v)); }
#endif
	hal_leds_init();
	hal_leds_clear();
	hal_leds_show();
	hal_display_init();
	hal_display_message("GENRA PLAY", "", "", "");
	if (genra_fast_size() > sizeof fastMem || genra_app_size() > sizeof appMem || genra_pool_size() > POOLN) {
		hal_display_message("GENRA PLAY", "MEMORY", "", "");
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
		if (now - tDraw >= 45u && genra_dirty()) { tDraw = now; frame(); }
		if (now - tLoad >= 200u) { tLoad = now; genra_load((int)(hal_audio_load_avg() / 100u)); }
		if (now - tDisp >= 1000u) { /* a dead display is started again */
			tDisp = now;
			if (hal_display_check()) bad = 0;
			else if (++bad >= 3) { bad = 0; if (hal_display_recover() == 0) fonts(); }
			if (!fontsUp) fonts();
		}
	}
}
