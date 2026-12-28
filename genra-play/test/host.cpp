// SPDX-License-Identifier: GPL-3.0-only
// The core on a PC: a folder as the card, checks, a WAV to hear, random fingers. host <card> <out.wav> [rounds]
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <string>
#include <vector>
#include <cmath>
#include <algorithm>
#include <new>
#define private public
#include "../core/App.hpp"
#undef private
namespace fs = std::filesystem;
static std::string card;
static std::map<uint32_t, std::string> dirOf, fileOf;
static uint32_t nextId = 10, simMs = 0;
static FILE* F;
extern "C" {
int pl_card(void) { return !card.empty(); }
int pl_dir(uint32_t cl, pl_dir_cb cb, void* ctx) {
	std::string d = cl ? dirOf[cl] : card;
	std::vector<fs::directory_entry> v(fs::directory_iterator(d), {});
	std::sort(v.begin(), v.end());
	int k = 0;
	for (auto& e : v) {
		std::string n = e.path().filename().string(), s;
		uint32_t id = nextId++;
		std::string x = e.is_directory() ? "" : n.size() > 4 ? n.substr(n.size() - 4) : "";
		if (n.size() == 11 && n.rfind("GENRA", 0) == 0) s = n;
		else {
			char b[13];
			snprintf(b, 13, "%.4s~%d", n.c_str(), ++k);
			s = b + x;
			for (char& c : s) c = c == ' ' ? '_' : (char) toupper(c);
		}
		(e.is_directory() ? dirOf : fileOf)[id] = e.path().string();
		cb(ctx, n.c_str(), s.c_str(), e.is_directory(), id, e.is_directory() ? 0 : (uint32_t) e.file_size());
	}
	return 0;
}
int pl_open(uint32_t c, uint32_t) { if (F) fclose(F); F = fopen(fileOf[c].c_str(), "rb"); return !F; }
int pl_seek(uint32_t p) { return fseek(F, (long) p, SEEK_SET); }
int pl_read(void* b, uint32_t n, uint32_t* g) { *g = (uint32_t) fread(b, 1, n, F); return 0; }
int pl_save(const char* n, const void* d, uint32_t len) { FILE* f = fopen((card + "/" + n).c_str(), "wb"); if (!f) return 1; fwrite(d, 1, len, f); fclose(f); return 0; }
int pl_load(const char* n, void* d, uint32_t cap, uint32_t* len) { FILE* f = fopen((card + "/" + n).c_str(), "rb"); if (!f) return 1; *len = (uint32_t) fread(d, 1, cap, f); fclose(f); return 0; }
uint32_t pl_ms(void) { return simMs; }
static int prims, prMax;
void pl_rect(int x, int y, int w, int h, uint32_t) { prims++; if (x < 0 || y < 0 || w < 0 || h < 0 || x + w > 321 || y + h > 241) { static int n; if (n++ < 8) printf("RECT OUT %d %d %d %d\n", x, y, w, h); } }
void pl_line(int, int, int, int, int, uint32_t) { prims++; }
void pl_text(int, int, int, uint32_t, int, const char* s) { prims += (int) strlen(s) / 2 + 1; }
}
using namespace gp;
static App* A;
static Dsp* D;
static std::vector<int16_t> out;
static float pk;
static double en;
static float lmx;
static long lsum, lcnt;
static bool keep;
static void run(float sec, bool draw = false) {
	int n = (int) (sec * 44100 / 128);
	static float L[128], R[128];
	static double acc = 0;
	for (int i = 0; i < n; i++) {
		genra_audio(L, R, 128);
		for (int k = 0; k < 128; k++) {
			if (!std::isfinite(L[k]) || !std::isfinite(R[k])) { printf("NOT FINITE\n"); exit(1); }
			if (D) lmx = std::max(lmx, D->lim), lsum += D->lim > .85f, lcnt++;
			pk = std::max(pk, std::max(std::fabs(L[k]), std::fabs(R[k]))), en += L[k] * L[k];
			if (keep) out.push_back((int16_t) (clampf(L[k], -1, 1) * 32767)), out.push_back((int16_t) (clampf(R[k], -1, 1) * 32767));
		}
		acc += 128. / 44.1;
		simMs = (uint32_t) acc;
		genra_poll();
		if (draw || (i & 15) == 0) {
			prims = 0;
			uint8_t l[8][20][3];
			genra_leds(l), genra_draw();
			prMax = std::max(prMax, prims);
		}
	}
}
static double level(float s) { pk = 0, en = 0; run(s); return std::sqrt(en / (s * 44100)); }
#define CHECK(x) do { if (!(x)) printf("FAIL line %d: %s\n", __LINE__, #x), fails++; else oks++; } while (0)
static int fails, oks;
int main(int c, char** v) {
	card = c > 1 ? v[1] : "";
	if (card == "-") card = "";
	pl_mem m;
	static std::vector<uint8_t> fast(genra_fast_size() + 64), app(genra_app_size() + 64);
	static std::vector<int16_t> pool(genra_pool_size());
	printf("fast %zu  app %zu  pool %zu bytes\n", genra_fast_size(), genra_app_size(), pool.size() * 2);
	m.fast = (void*) (((uintptr_t) fast.data() + 63) & ~63ull), m.app = (void*) (((uintptr_t) app.data() + 63) & ~63ull), m.pool = pool.data(), m.poolSamples = (uint32_t) pool.size();
	genra_init(&m, 5);
	A = (App*) m.app, D = (Dsp*) m.fast;
	run(6);
	if (!card.empty()) {
		printf("%d files %d folders; kiste %d breaks %d; kits %d; kiste folders %d\n", A->lib.nf, A->lib.nd, A->lib.n[KD_KISTE], A->lib.n[KD_BREAK], A->lib.nKits, A->lib.nFolders);
		static const char* K[] = {"KICK", "SNARE", "RIM", "CLAP", "CH", "OH", "TOM", "PERC", "BREAK", "KISTE", "-"};
		for (int i = 0; i < A->lib.nf && i < 60; i++) { char b[100]; A->lib.path(i, b, 100); printf("  %-6s %-24s %s\n", K[A->lib.f[i].kind], A->lib.f[i].name, b); CHECK(A->lib.find(b) == i); }
		for (int i = 0; i < A->lib.nFolders; i++) printf("  folder %s\n", A->lib.d[A->lib.folder[i]].name);
	}
	genra_key(KEY_PLAY, 1);
	double a = level(4);
	printf("plays: rms %.3f peak %.3f\n", a, pk);
	CHECK(a > 0.02 && pk <= 1.0f);
	if (!card.empty() && c < 4) {
		for (int i = 0; i < 8; i++) {
			genra_pad(1, 19, 1), genra_key(KEY_A, 1), run(1.2f);
			const LoopInfo& L = A->loop[A->kCur];
			printf("NEXT %-24s bpm %.1f key %d bars %d start %u n %u from %u ch %d speed %.1f\n", A->lib.f[L.file].name, L.t.bpm, L.key, L.l.bars, L.l.start, L.l.n, L.from, L.l.ch, D->c.kSpeed);
			CHECK(L.l.start + L.l.n <= L.l.total);
		}
		int k = A->kCur; genra_key(KEY_L, 1); CHECK(A->kCur != k); genra_key(KEY_R, 1);
		genra_pad(2, 2, 1); run(1); 
		for (int b = 0; b < 8; b++) printf("break %c %-24s bars %d bpm %.1f n %u ok %d\n", 'A' + b, A->br[b].name, A->br[b].l.bars, A->br[b].bpm, A->br[b].l.n, A->br[b].ok);
	}
	// save, change, load
	if (!card.empty()) {
		genra_button(B_PATT, 1), genra_key(KEY_A, 1);
		CHECK(A->rows > 3);
		hh::Pattern* was = new hh::Pattern(A->S().p); int st = A->set.style, rows = A->rows; float bpm = D->c.bpm;
		CHECK(A->save(3));
		printf("song file: %ju bytes\n", (uintmax_t) fs::file_size(card + "/GENRA04.GPL"));
		genra_pad(1, 19, 1), genra_key(KEY_A, 1), run(1); CHECK(A->save(3));
		A->setStyle(40), run(1);
		CHECK(memcmp(&A->S().p.drum, &was->drum, sizeof was->drum));
		CHECK(A->loadSong(3));
		CHECK(!memcmp(&A->S().p.drum, &was->drum, sizeof was->drum) && A->set.style == st && A->rows == rows && D->c.bpm == bpm);
		run(4); CHECK(A->kCur >= 0); 
	}
	// every style, key, page: sounds, no overflow
	A->play(true);
	double lo = 9, hi = 0;
	for (int s = 0; s < hh::NUM_STYLES; s++) {
		A->setStyle(s); double l = level(1.5f);
		lo = std::min(lo, l), hi = std::max(hi, l);
		if (l < 0.01 || pk > 1.f) printf("style %s rms %.3f peak %.2f\n", hh::STYLES[s].name, l, pk), fails++;
	}
	printf("before the limiter: highest %.2f, limited %.0f %% of the time\n", lmx, 100. * lsum / lcnt);
	printf("%d styles: rms %.3f .. %.3f\n", hh::NUM_STYLES, lo, hi);
	for (int g = 1; g < 8; g++) for (int t = 0; t < 6; t++) { A->S().seed[t].gen = (uint8_t) g; A->rollGroup(A->S(), t); run(0.05f); }
	{ // the same seed gives the same notes
		Slot* x = new Slot(A->S()); for (int g = 0; g < 8; g++) for (int t = 0; t < 6; t++) { x->seed[t].gen = (uint8_t) g, x->seed[t].seed = 4711; A->rollGroup(*x, t); hh::Pattern p = x->p; x->seed[t].seed = 9; A->rollGroup(*x, t); x->seed[t].seed = 4711; A->rollGroup(*x, t);
			{ bool eq = true; for (int a_ = 0; a_ < 8; a_++) for (int b_ = 0; b_ < 64; b_++) eq &= p.drum[a_][b_].vel == x->p.drum[a_][b_].vel && p.drum[a_][b_].off == x->p.drum[a_][b_].off && p.drum[a_][b_].ratchet == x->p.drum[a_][b_].ratchet; CHECK(eq); } CHECK(!memcmp(p.bass, x->p.bass, sizeof p.bass)); CHECK(!memcmp(p.mel, x->p.mel, sizeof p.mel)); } }
	// something to hear
	if (c > 2 && v[2][0] != '-') {
		keep = true;
		for (int s : {1, 12, 30}) { A->defaults(); A->setStyle(s); A->makeSong(); A->songMode = true; A->play(true); run(16); }
		keep = false;
		FILE* f = fopen(v[2], "wb"); uint32_t n = (uint32_t) out.size() * 2; uint32_t h[11] = {0x46464952, n + 36, 0x45564157, 0x20746d66, 16, 0x00020001, 44100, 176400, 0x00100004, 0x61746164, n}; fwrite(h, 1, 44, f); fwrite(out.data(), 1, n, f); fclose(f);
	}
	if (c > 3 && !strcmp(v[3], "tempo")) { // GENRA's own beats: is their tempo found?
		int hit = 0, dbl = 0, onei = 0;
		genra_key(KEY_PLAY, 1); if (D->playing) genra_key(KEY_PLAY, 1);
		for (int s = 0; s < 70; s++) {
			A->songMode = false; A->defaults(); D->c.level[X_KISTE] = D->c.level[X_BREAK] = 0; A->setStyle(s); run(1);
			if (D->playing) genra_key(KEY_PLAY, 1);
			run(0.2f); genra_key(KEY_PLAY, 1);
			run(0.3f + 0.05f * (float) (s % 11)); 
			int st = D->step; float fr = 1.f - D->phase / D->period(); out.clear(); keep = true; run(8); keep = false;
			static float w[7600]; Tempo t = tempoOfSong(out.data(), (uint32_t) out.size() / 2, 2, 44100, 2, w);
			float r = std::log2(t.bpm / D->c.bpm), f = std::fabs(r - std::round(r));
			bool ok = f < 0.008f; hit += ok && std::fabs(r) < .1f, dbl += ok && std::fabs(r) >= .1f;
			float pos = (float) (t.start + 200) / D->period() + (float) st + fr; int beat = (int) std::lround(pos) & 15;
			if (getenv("POS")) printf("%-20s pos %.2f ok %d r %.2f\n", hh::STYLES[s].name, std::fmod(pos, 16.f), ok, r);
			onei += beat == 0 || beat == 8 || (ok && r < -.5f && beat == 8);
			if (!ok) printf("%-24s %.1f found %.1f\n", hh::STYLES[s].name, D->c.bpm, t.bpm);
		}
		printf("tempo right %d, half or double %d of 70; on the one %d\n", hit, dbl, onei);
		return 0;
	}
	if (!card.empty()) { // a seed changed while the song plays is seen on the pads
		A->makeSong(), A->songMode = true, A->play(true), run(2);
		A->group = S_MEL; genra_pad(7, 19, 1), genra_pad(1, 4, 1), run(0.1f);
		int n = 0; for (int i = 0; i < 64; i++) n += A->base.mel[i].pitch >= 0;
		CHECK(n > 8);
	}
	// random fingers
	int rounds = c > 3 ? atoi(v[3]) : 20000; srand(c > 4 ? (unsigned) atoi(v[4]) : 1);
	auto t0 = std::chrono::steady_clock::now();
	for (int i = 0; i < rounds; i++) {
		int q = rand() % 100;
		if (q < 50) { int r = rand() % 8, k = rand() % 100 < 8 ? 16 + rand() % 4 : rand() % 16; genra_pad(r, k, 1); if (rand() % 3) genra_pad(r, k, 0); }
		else if (q < 75) genra_knob(rand() % 15, rand() % 9 - 4);
		else if (q < 80) genra_encoder(rand() % 5 - 2);
		else if (q < 83) genra_push(rand() & 1);
		else if (q < 92) genra_key(rand() % 5, 1);
		else genra_button(rand() % 6, rand() & 1);
		run(0.003f * (float) (1 + rand() % 12), rand() % 5 == 0);
		const Bar* b = D->cur; if (b) for (const Loop* l : {&b->kiste, &b->brk}) if (l->d && (l->start + l->n > l->total || l->bars < 1)) { printf("BAD LOOP\n"); exit(1); }
		if (A->cur < 0 || A->cur > 63 || A->rows > 32 || A->nJobs > 48) { printf("BAD STATE\n"); exit(1); }
	}
	printf("%d random moves: peak %.2f, most primitives %d, %.0f s\n", rounds, pk, prMax, std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
	printf("%d ok, %d fail\n", oks, fails);
	return fails != 0;
}
