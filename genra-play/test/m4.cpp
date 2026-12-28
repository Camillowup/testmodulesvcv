// SPDX-License-Identifier: GPL-3.0-only
// How much the audio costs on a Cortex-M4F: instructions a block, counted by QEMU (mps2-an386, -icount shift=0).
#include "../core/App.hpp"
#include <cstdio>
using namespace gp;
extern "C" {
static uint32_t ms;
uint32_t gpT[16];
int pl_card(void) { return 0; }
int pl_dir(uint32_t, pl_dir_cb, void*) { return -1; }
int pl_open(uint32_t, uint32_t) { return -1; }
int pl_seek(uint32_t) { return -1; }
int pl_read(void*, uint32_t, uint32_t*) { return -1; }
int pl_save(const char*, const void*, uint32_t) { return -1; }
int pl_load(const char*, void*, uint32_t, uint32_t*) { return -1; }
uint32_t pl_ms(void) { return ms; }
void pl_rect(int, int, int, int, uint32_t) {}
void pl_line(int, int, int, int, int, uint32_t) {}
void pl_text(int, int, int, uint32_t, int, const char*) {}
}
static uint8_t fast[80000] __attribute__((aligned(32)));
static uint8_t app[3900000] __attribute__((section(".psram"), aligned(32)));
static int16_t pool[12 * 88200 + 9 * 176400 + 40 * 30000] __attribute__((section(".psram"), aligned(32)));
#define ST ((volatile uint32_t*) 0xE000E010)
static uint32_t t0() { return ST[2]; }
static uint32_t since(uint32_t a) { return ((a - ST[2]) & 0xffffff) * 40; } // 25 MHz, one instruction a nanosecond
static App* A;
static Dsp* D;
static float L[128], R[128];
static uint32_t worst, hist[40];
static double sum;
static uint32_t blocks, pollWorst;
static void run(int n) {
	memset(gpT, 0, sizeof gpT);
	worst = 0, sum = 0, blocks = 0, pollWorst = 0;
	memset(hist, 0, sizeof hist);
	for (int i = 0; i < n; i++) {
		uint32_t a = t0();
		genra_audio(L, R, 128);
		uint32_t c = since(a);
		sum += c, blocks++;
		if (c > worst) worst = c;
		hist[c / 15000 > 39 ? 39 : c / 15000]++;
		ms += 3;
		a = t0();
		genra_poll();
		c = since(a);
		if (c > pollWorst) pollWorst = c;
	}
}
static void say(const char* n) { // 180 MHz, 344.5 blocks a second: 522449 cycles a block
	printf("%-34s mean %7lu  worst %7lu instructions a block: %3d %% / %3d %% at one cycle each; main loop at most %lu\n", n, (unsigned long) (sum / blocks), (unsigned long) worst, (int) (sum / blocks / 5224.5), (int) (worst / 5224.5), (unsigned long) pollWorst);
	static const char* const N[10] = {"steps", "kit", "loops", "bass", "melody", "pads", "mixer", "dj", "hall/echo", "colour"};
	for (int i = 0; i < 10; i++)
		printf("  %s %lu", N[i], (unsigned long) ((unsigned long long) gpT[i] * 40 / blocks));
	printf("\n");
}
__attribute__((noinline)) static void paint() { volatile uint32_t* p = (uint32_t*) __builtin_frame_address(0) - 64; for (int i = 0; i < 30000; i++) *--p = 0xA5A5A5A5u; }
int main() {
	uint32_t* top = (uint32_t*) __builtin_frame_address(0);
	paint();
	ST[1] = 0xffffff, ST[2] = 0, ST[0] = 5;
	*(volatile uint32_t*) 0xE000EF3C |= 3u << 24;
	uint32_t v; __asm volatile("vmrs %0, fpscr" : "=r"(v)); v |= 3u << 24; __asm volatile("vmsr fpscr, %0" : : "r"(v));
	printf("sizeof Dsp %u, app %u, pool %lu bytes\n", (unsigned) genra_fast_size(), (unsigned) genra_app_size(), (unsigned long) genra_pool_size() * 2);
	if (genra_fast_size() > sizeof fast || genra_app_size() > sizeof app || genra_pool_size() * 2 > sizeof pool) { printf("TOO BIG\n"); return 1; }
	pl_mem m = {fast, app, pool, sizeof pool / 2};
	genra_init(&m, 5);
	A = (App*) app, D = (Dsp*) fast;
	run(600); say("stopped, the kits being made");
	A->play(true); run(1400); say("Old School");
	A->setStyle(1); D->c.mute = 0; run(1000); say("  and a break");
	// a loop to turn (a break as KISTE's)
	A->loop[0].l = A->br[1].l, A->loop[0].l.ch = 1, A->loop[0].file = 0, A->kCur = 0, A->touch(); run(1000); say("  and a loop");
	D->c.color = C_CHORUS, D->c.djFilter = -.3f, D->c.kFilter = .3f, D->c.kDrive = .4f, D->c.kLow = .7f, D->c.bFilter = -.3f, D->c.bPunch = .5f, D->c.bDrive = .5f, D->c.chorus = 63, D->c.lofi = 63; run(1000); say("  and every effect");
	for (int s : {12, 20, 30, 33, 45, 56, 60, 65}) { A->setStyle(s); run(700); char b[40]; snprintf(b, 40, "everything, %s", hh::STYLES[s].name); say(b); }
	for (KitPar& p : D->kit) p.drive = .5f, p.cut = .5f, p.bits = .5f;
	D->c.dj = 1 << DJ_ST8; for (int t = 0; t < 3; t++) A->setModel(t, t == 0 ? 3 : 0); run(700); say("everything, the heaviest sounds");
	for (int r = 0; r < 8; r++) { genra_pad(r, 19, 1); for (int i = 0; i < 8; i++) for (int c = 0; c < 16; c += 2) genra_pad(i, c, 1), genra_pad(i, c, 0); for (int k = 0; k < 5; k++) genra_key(k, 1); for (int k = 0; k < 15; k++) genra_knob(k, 2); genra_draw(); run(3); }
	uint32_t* p = top - 30000;
	while (p < top && *p == 0xA5A5A5A5u) p++;
	printf("stack used: %d bytes\n", (int) (top - p) * 4);
	return 0;
}
