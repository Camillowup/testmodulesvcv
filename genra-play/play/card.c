/* SPDX-License-Identifier: GPL-3.0-only
 * GENRA PLAY: the SD card. Mounting, retries and the slow clock as Moth does it (MIT, see README). Folders are read here
 * and not by libplay's fat32_list, because the Polyend Play's own samples have long names, which that leaves out. */
#include "card.h"
#include "../core/plat.h"
#include <string.h>

static fat32_t fs;
static int up, fast;
static uint8_t sec[512];          /* one sector for folders and the FAT */
static uint32_t secLba = ~0u;
#define RUN 32u                   /* sectors read ahead of a file */
static uint8_t buf[RUN * 512u] __attribute__((aligned(4)));

static int rd1(uint32_t lba, void *b)
{
	for (int i = 0; i < 4; i++) {
		if (hal_sd_read_block(lba, b) == 0) return 0;
		if (i == 1 && fast) { fast = 0; (void)hal_sd_set_clock(0); }
	}
	return -1;
}
static int d_read(void *c, uint32_t lba, void *b) { (void)c; return rd1(lba, b); }
static int d_write(void *c, uint32_t lba, const void *b) { (void)c; return hal_sd_write_block(lba, b); }
static int d_sync(void *c) { (void)c; return hal_sd_sync(); }
static int d_multi(void *c, uint32_t lba, void *b, uint32_t n) { (void)c; return hal_sd_read_blocks(lba, b, n); }

int card_mount(void)
{
	fat32_dev_t dev = { d_read, d_write, NULL, d_sync, NULL, d_multi };
	int rc = -1;
	up = fast = 0, secLba = ~0u;
	for (int i = 0; i < 3 && rc != 0; i++) {
		rc = hal_sd_init();
		if (rc != 0) { uint32_t t = hal_millis(); while (hal_millis() - t < 20u) { } }
	}
	if (rc != 0) return -1;
	fast = hal_sd_set_clock(1) == 0;
	rc = fat32_mount(&fs, &dev);
	if (rc != 0) {
		(void)hal_sd_init();
		(void)hal_sd_set_clock(0);
		fast = 0;
		rc = fat32_mount(&fs, &dev);
	}
	if (rc != 0 || fs.bps != 512 || fs.spc == 0) return -1;
	up = 1;
	return 0;
}
int pl_card(void) { return up; }

static uint32_t lbaOf(uint32_t c) { return fs.data_lba + (c - 2u) * fs.spc; }
static int sector(uint32_t lba)
{
	if (lba == secLba) return 0;
	secLba = ~0u;
	if (rd1(lba, sec) != 0) return -1;
	secLba = lba;
	return 0;
}
static uint32_t nextOf(uint32_t c)
{
	if (c < 2u || c > fs.max_cluster || sector(fs.fat_lba + c / 128u) != 0) return 0x0FFFFFFFu;
	const uint8_t *p = sec + (c % 128u) * 4u;
	return (p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24) & 0x0FFFFFFFu;
}
static int good(uint32_t c) { return c >= 2u && c <= fs.max_cluster; }

int pl_dir(uint32_t c, pl_dir_cb cb, void *ctx)
{
	static uint8_t dsec[512];
	static char ln[264];
	static const uint8_t at[13] = { 1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30 };
	int have = 0, clusters = 0;
	uint8_t sum = 0;
	if (!up) return -1;
	if (!c) c = fs.root_cluster;
	while (good(c) && clusters++ < 4096) {
		for (uint32_t s = 0; s < fs.spc; s++) {
			if (rd1(lbaOf(c) + s, dsec) != 0) return -1;
			for (int o = 0; o < 512; o += 32) {
				const uint8_t *e = dsec + o;
				if (e[0] == 0) return 0;
				if (e[0] == 0xE5) { have = 0; continue; }
				if ((e[11] & 0x3F) == 0x0F) { /* a piece of a long name, the last first */
					int n = (e[0] & 0x1F) - 1;
					if (e[0] & 0x40) { memset(ln, 0, sizeof ln); have = 1; sum = e[13]; }
					if (n < 0 || n > 19 || e[13] != sum) { have = 0; continue; }
					for (int i = 0; i < 13; i++) {
						unsigned u = e[at[i]] | (unsigned)e[at[i] + 1] << 8;
						ln[n * 13 + i] = u == 0xFFFF ? 0 : u < 128 ? (char)u : '_';
					}
					continue;
				}
				if (!(e[11] & 0x08) && e[0] != '.') {
					char sh[13];
					int k = 0;
					uint8_t x = 0;
					for (int i = 0; i < 11; i++) x = (uint8_t)(((x & 1) << 7) + (x >> 1) + e[i]);
					for (int i = 0; i < 8 && e[i] != ' '; i++) sh[k++] = (char)(i == 0 && e[0] == 5 ? 0xE5 : e[i]);
					if (e[8] != ' ') { sh[k++] = '.'; for (int i = 8; i < 11 && e[i] != ' '; i++) sh[k++] = (char)e[i]; }
					sh[k] = 0;
					uint32_t cl = (uint32_t)(e[20] | e[21] << 8) << 16 | (uint32_t)(e[26] | e[27] << 8);
					uint32_t size = e[28] | (uint32_t)e[29] << 8 | (uint32_t)e[30] << 16 | (uint32_t)e[31] << 24;
					if (!(e[11] & 0x02) && (good(cl) || !(e[11] & 0x10))) /* hidden ones stay out */
						cb(ctx, have && x == sum ? ln : sh, sh, (e[11] & 0x10) != 0, cl, size);
				}
				have = 0;
			}
		}
		c = nextOf(c);
	}
	return 0;
}

/* ---- one file: read ahead in runs, clusters followed as it goes */
static uint32_t f0, fsize, fpos, fc, fci; /* first cluster, size, place, cluster number fci of the chain */
static uint32_t bLba, bN;
int pl_open(uint32_t c, uint32_t size)
{
	if (!up || !good(c)) return -1;
	f0 = fc = c, fci = 0, fsize = size, fpos = 0, bN = 0;
	return 0;
}
int pl_seek(uint32_t p)
{
	if (p > fsize) return -1;
	fpos = p;
	return 0;
}
int pl_read(void *out, uint32_t n, uint32_t *got)
{
	uint8_t *d = (uint8_t *)out;
	*got = 0;
	if (n > fsize - fpos) n = fsize - fpos;
	while (n) {
		uint32_t cs = fs.spc * 512u, ci = fpos / cs, in = fpos % cs;
		if (ci < fci) fc = f0, fci = 0;
		while (fci < ci) {
			fc = nextOf(fc);
			if (!good(fc)) return *got ? 0 : -1;
			fci++;
		}
		uint32_t s = in / 512u, lba = lbaOf(fc) + s, o = in % 512u;
		if (!bN || lba < bLba || lba >= bLba + bN) {
			uint32_t k = fs.spc - s, left = (fsize - fpos + o + 511u) / 512u;
			if (k > RUN) k = RUN;
			if (k > left) k = left;
			bN = 0;
			if (k < 2 || hal_sd_read_blocks(lba, buf, k) != 0) {
				for (uint32_t i = 0; i < k; i++)
					if (rd1(lba + i, buf + i * 512u) != 0) return -1;
			}
			bLba = lba, bN = k;
		}
		uint32_t have = (bLba + bN - lba) * 512u - o, m = n < have ? n : have;
		memcpy(d, buf + (lba - bLba) * 512u + o, m);
		d += m, n -= m, fpos += m, *got += m;
	}
	return 0;
}
static void path(char *p, const char *name) { p[0] = '/'; strncpy(p + 1, name, 13); p[14] = 0; }
int pl_save(const char *name, const void *data, uint32_t n)
{
	char p[16];
	if (!up) return -1;
	path(p, name);
	secLba = ~0u;
	return fat32_write_file_atomic(&fs, p, data, n);
}
int pl_load(const char *name, void *data, uint32_t cap, uint32_t *n)
{
	char p[16];
	*n = 0;
	if (!up) return -1;
	path(p, name);
	(void)fat32_recover_atomic(&fs, p);
	return fat32_read_file(&fs, p, data, cap, n);
}
uint32_t pl_ms(void) { return hal_millis(); }
