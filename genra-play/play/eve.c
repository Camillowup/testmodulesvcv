/* SPDX-License-Identifier: GPL-3.0-only */
#include "eve.h"
#include "play_hal.h"
#include <string.h>
int eve_speed, eve_reads, eve_lost;
#ifdef SIM_BUILD
#include "hal_eve_cmd.h"
int eve_start(void) { eve_reads = 1; return 0; }
int eve_put(uint32_t a, const void *d, uint32_t n) { return hal_display_upload_ramg(a, d, n); }
int eve_list(uint32_t *w, int n)
{
	if (eve_cmdb_begin() != 0) return -1;
	eve_cmdb_word(0xFFFFFF00u);
	for (int i = 1; i < n; i++) eve_cmdb_word(w[i]);
	eve_cmdb_word(0xFFFFFF01u);
	return eve_cmdb_end();
}
void eve_watch(void) {}
#else
#include "mk66_regs.h"
/* 90 MHz / 3 * 2 / BR: 15, 7.5, 3.75 MHz. libplay takes 30, the most the chip allows; reading back is tight there. */
static const uint32_t CTAR[3] = { 0xB8011111u, 0xB8011113u, 0xB8011114u };
static void speed(int s) { eve_speed = s; SPI2->SPI2_CTAR0 = CTAR[s]; }
static void cs(int on)
{
	if (on) GPIOD->GPIOD_PCOR = 1u << 15;
	else {
		GPIOD->GPIOD_PSOR = 1u << 15;
		for (volatile int i = 0; i < 20; i++) { }
	}
}
/* b: three free bytes, then the data */
static int send(uint32_t addr, uint8_t *b, uint32_t n)
{
	int rc = -1;
	b[0] = (uint8_t)(0x80u | ((addr >> 16) & 0x3Fu)), b[1] = (uint8_t)(addr >> 8), b[2] = (uint8_t)addr;
	hal_eve_busy_enter();
	for (int k = 0; k < 3 && rc != 0; k++) {
		cs(1);
		rc = hal_spi2_write_buf(b, n + 3u);
		cs(0);
	}
	hal_eve_busy_leave();
	return rc;
}
static void reg(uint32_t addr, uint32_t v)
{
	uint8_t b[7];
	for (int i = 0; i < 4; i++) b[3 + i] = (uint8_t)(v >> (8 * i));
	(void)send(addr, b, 4);
}
static int id(void)
{
	int ok = 0;
	for (int i = 0; i < 8; i++) ok += (hal_eve_read_reg(0x302000u) & 0xFFu) == 0x7Cu;
	return ok == 8;
}
/* a pattern there and back */
static int sound(void)
{
	static uint8_t a[3 + 256], b[256];
	for (int r = 0; r < 4; r++) {
		for (int i = 0; i < 256; i++) a[3 + i] = (uint8_t)(i * 73 + r * 41 + (i >> 3));
		if (send(0xF0000u, a, 256) != 0 || hal_display_read_ramg(0xF0000u, b, 256) != 0 || memcmp(a + 3, b, 256)) return 0;
	}
	return 1;
}
int eve_start(void)
{
	eve_reads = 0;
	for (int s = 0; s < 3; s++) {
		speed(s);
		if (id() && sound()) { eve_reads = 1; break; }
	}
	if (!eve_reads) speed(1); /* writing alone will have to do */
	reg(0x302020u, 0);        /* nothing is held in reset */
	return eve_reads ? 0 : -1;
}
int eve_put(uint32_t addr, const void *data, uint32_t len)
{
	static uint8_t b[3 + 512], c[512];
	const uint8_t *d = (const uint8_t *)data;
	int bad = 0;
	for (uint32_t o = 0; o < len; o += 512u) {
		uint32_t n = len - o < 512u ? len - o : 512u;
		int ok = 0;
		for (int k = 0; k < 4 && !ok; k++) {
			memcpy(b + 3, d + o, n);
			ok = send(addr + o, b, n) == 0;
			if (ok && eve_reads) ok = hal_display_read_ramg(addr + o, c, n) == 0 && !memcmp(c, d + o, n);
		}
		bad += !ok;
	}
	return bad ? -1 : 0;
}
int eve_list(uint32_t *w, int n)
{
	/* the chip takes the list with the next picture; pictures here are 45 ms apart, so the one before is long taken */
	uint8_t *b = (uint8_t *)w + 1; /* words[0] holds the address, right before the data */
	if (n < 2 || n > 2049) return -1;
	if (send(0x300000u, b, (uint32_t)(n - 1) * 4u) != 0) return -1;
	reg(0x302054u, 2);
	return 0;
}
void eve_watch(void)
{
	static int bad;
	if (!eve_reads || id()) { bad = 0; return; }
	if (++bad < 3) return;
	bad = 0, eve_lost++;
	(void)hal_display_recover();
	(void)eve_start();
}
#endif
