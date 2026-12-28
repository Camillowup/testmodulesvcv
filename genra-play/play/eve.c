/* SPDX-License-Identifier: GPL-3.0-only */
#include "eve.h"
#include "play_hal.h"
#include <string.h>
int eve_speed, eve_reads, eve_lost;
#ifdef SIM_BUILD
#include "hal_eve_cmd.h"
int eve_start(uint32_t *r) { (void)r; eve_reads = 1; return 0; }
int eve_put(uint32_t a, const void *d, uint32_t n) { return hal_display_upload_ramg(a, d, n); }
int eve_list(uint32_t *w, int n)
{
	if (eve_cmdb_begin() != 0) return -1;
	eve_cmdb_word(0xFFFFFF00u);
	for (int i = 1; i < n; i++) eve_cmdb_word(w[i]);
	eve_cmdb_word(0xFFFFFF01u);
	return eve_cmdb_end();
}
void eve_colour(int way, uint32_t rgb) { (void)way, (void)rgb; }
#else
#include "mk66_regs.h"
#include "hal_leds.h"
/* Three ways to the chip, from the surest to the fastest:
 *   0  a frame of its own for every word, a byte at a time: how libplay's start puts up its blue, seen on the real thing
 *   1  one long frame, a byte at a time
 *   2  one long frame through the SPI's queue (0.1 and 0.2 did it so, and the screen stayed blue) */
static void cs(int on)
{
	if (on) GPIOD->GPIOD_PCOR = 1u << 15;
	else {
		GPIOD->GPIOD_PSOR = 1u << 15;
		for (volatile int i = 0; i < 10; i++) { }
	}
}
static void head(uint32_t a)
{
	(void)hal_spi2_xfer((uint8_t)(0x80u | ((a >> 16) & 0x3Fu)));
	(void)hal_spi2_xfer((uint8_t)(a >> 8));
	(void)hal_spi2_xfer((uint8_t)a);
}
static void send(int way, uint32_t addr, const uint8_t *d, uint32_t n)
{
	hal_eve_busy_enter();
	if (way == 0)
		for (uint32_t o = 0; o < n; o += 4u) {
			cs(1);
			head(addr + o);
			for (uint32_t i = 0; i < 4u && o + i < n; i++) (void)hal_spi2_xfer(d[o + i]);
			cs(0);
		}
	else if (way == 1) {
		cs(1);
		head(addr);
		for (uint32_t i = 0; i < n; i++) (void)hal_spi2_xfer(d[i]);
		cs(0);
	} else {
		static uint8_t b[3 + 256];
		for (uint32_t o = 0; o < n; o += 256u) {
			uint32_t k = n - o < 256u ? n - o : 256u, a = addr + o;
			b[0] = (uint8_t)(0x80u | ((a >> 16) & 0x3Fu)), b[1] = (uint8_t)(a >> 8), b[2] = (uint8_t)a;
			memcpy(b + 3, d + o, k);
			cs(1);
			(void)hal_spi2_write_buf(b, k + 3u);
			cs(0);
		}
	}
	hal_eve_busy_leave();
}
static void reg(uint32_t a, uint32_t v) { send(0, a, (const uint8_t *)&v, 4); }
/* a pattern there by one way, and back */
static int sound(int way)
{
	static uint8_t a[256], b[256];
	for (int r = 0; r < 4; r++) {
		for (int i = 0; i < 256; i++) a[i] = (uint8_t)(i * 73 + r * 41 + way * 17 + (i >> 3));
		send(way, 0xF0000u, a, 256);
		if (hal_display_read_ramg(0xF0000u, b, 256) != 0 || memcmp(a, b, 256)) return 0;
	}
	return 1;
}
/* the whole screen in one colour */
void eve_colour(int way, uint32_t rgb)
{
	uint32_t l[3] = { 0x02000000u | (rgb & 0xFFFFFFu), 0x26000007u, 0 };
	send(way, 0x300000u, (const uint8_t *)l, 12);
	reg(0x302054u, 2);
}
/* res: how the tests went, a bit each: 0 the chip answers, 1 to 3 the ways 0 to 2 there and back */
int eve_start(uint32_t *res)
{
	int ok = 0;
	*res = 0;
	for (int i = 0; i < 8; i++) ok += (hal_eve_read_reg(0x302000u) & 0xFFu) == 0x7Cu;
	if (ok == 8) *res |= 1u;
	for (int w = 0; w < 3; w++) if (sound(w)) *res |= 2u << w;
	eve_reads = (*res & 3u) == 3u;
	eve_speed = 0;          /* the way taken */
	return eve_reads ? 0 : -1;
}
int eve_put(uint32_t addr, const void *data, uint32_t len)
{
	static uint8_t c[256];
	const uint8_t *d = (const uint8_t *)data;
	int bad = 0;
	for (uint32_t o = 0; o < len; o += 256u) {
		uint32_t n = len - o < 256u ? len - o : 256u;
		int ok = 0;
		for (int k = 0; k < 3 && !ok; k++) {
			send(eve_speed, addr + o, d + o, n);
			ok = !eve_reads || (hal_display_read_ramg(addr + o, c, n) == 0 && !memcmp(c, d + o, n));
		}
		bad += !ok;
	}
	return bad ? -1 : 0;
}
int eve_list(uint32_t *w, int n)
{
	/* the chip takes the list with the next picture; pictures here are 45 ms apart, so the one before is long taken */
	if (n < 2 || n > 2049) return -1;
	send(eve_speed, 0x300000u, (const uint8_t *)(w + 1), (uint32_t)(n - 1) * 4u);
	reg(0x302054u, 2);
	return 0;
}
#endif
