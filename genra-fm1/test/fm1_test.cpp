// SPDX-License-Identifier: GPL-3.0-only
// GENRA FM without a page: all 70 styles with both sound engines, song mode, every knob and key at random. The sound has to stay
// finite and under full scale, nothing may hang. With a folder as argument it writes screens (.ppm) and sound (.wav).
#include "App.hpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
using namespace gfm;
static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: " __VA_ARGS__); printf("\n"); fails++; } } while (0)
static App* A;
static std::vector<float> rec;
static bool keep = false;
struct Lv { float pk, rms; };
static Lv run(float sec) {
	float L[BLOCK], R[BLOCK], pk = 0.f;
	double e = 0.;
	int n = (int) (sec * 44100.f / BLOCK);
	for (int b = 0; b < n; b++) {
		A->render(L, R);
		for (int i = 0; i < BLOCK; i++) {
			if (!std::isfinite(L[i]) || !std::isfinite(R[i])) {
				CHECK(false, "not finite, style %d", A->s.set.style);
				return {0, 0};
			}
			pk = std::fmax(pk, std::fmax(std::fabs(L[i]), std::fabs(R[i]))), e += L[i] * L[i];
			if (keep)
				rec.push_back(L[i]), rec.push_back(R[i]);
		}
		if (b % 30 == 0)
			A->draw();
	}
	return {pk, (float) std::sqrt(e / (n * BLOCK))};
}
static void shot(const std::string& f) {
	A->draw();
	FILE* o = fopen(f.c_str(), "wb");
	fprintf(o, "P6 240 240 255\n");
	for (uint16_t p : A->fb) {
		uint8_t c[3] = {(uint8_t) ((p >> 11) * 255 / 31), (uint8_t) ((p >> 5 & 63) * 255 / 63), (uint8_t) ((p & 31) * 255 / 31)};
		fwrite(c, 1, 3, o);
	}
	fclose(o);
}
static void wav(const std::string& f) {
	FILE* o = fopen(f.c_str(), "wb");
	uint32_t d = (uint32_t) rec.size() * 2, sr = 44100;
	auto u4 = [&](uint32_t v) { fwrite(&v, 4, 1, o); };
	auto u2 = [&](uint16_t v) { fwrite(&v, 2, 1, o); };
	fwrite("RIFF", 1, 4, o), u4(36 + d), fwrite("WAVEfmt ", 1, 8, o), u4(16), u2(1), u2(2), u4(sr), u4(sr * 4), u2(4), u2(16), fwrite("data", 1, 4, o), u4(d);
	for (float x : rec)
		u2((uint16_t) (int16_t) (x * 32767.f));
	fclose(o), rec.clear();
}
int main(int argc, char** argv) {
	std::string dir = argc > 1 ? std::string(argv[1]) + "/" : "";
	A = new App;
	A->init(44100.f, 5);
	A->button(B_PLAY, true);
	for (int e = 0; e < 2; e++) {
		for (int t = 0; t < NT; t++)
			A->page = P_SOUND, A->track = t, A->sub = 0, A->turn(E_K1, e ? 1 : -1);
		for (int st = 0; st < hh::NUM_STYLES; st++) {
			A->setStyle(st);
			run(0.3f);
			for (float& p : A->trackPeak)
				p = 0.f;
			float mx[NT] = {};
			Lv l = {0, 0};
			for (int i = 0; i < 12; i++) {
				Lv q = run(0.25f);
				l.pk = std::fmax(l.pk, q.pk), l.rms = std::fmax(l.rms, q.rms);
				for (int t = 0; t < NT; t++)
					mx[t] = std::fmax(mx[t], A->trackPeak[t]);
			}
			CHECK(l.pk <= 1.f && l.rms > 0.02f, "style %d engines %d: peak %.2f rms %.3f", st, e, l.pk, l.rms);
			for (int t = 0; t < NT; t++)
				CHECK(mx[t] > 0.02f && mx[t] < 4.f, "%s engines %d: track %d peak %.3f", hh::STYLES[st].name, e, t, mx[t]);
			if (st % 9 == 0)
				printf("%-22s e%d  rms %.3f  tracks %.2f %.2f %.2f %.2f\n", hh::STYLES[st].name, e, l.rms, mx[0], mx[1], mx[2], mx[3]);
		}
	}
	// every sound at a few notes
	A->button(B_PLAY, true);
	for (int e = 0; e < 2; e++)
		for (int t = 1; t < NT; t++) {
			A->page = P_SOUND, A->track = t, A->sub = 0;
			A->turn(E_K1, e ? 1 : -1);
			for (int i = 0; i < 16; i++) {
				run(1.5f);
				A->trackPeak[t] = 0.f;
				A->key(7, true);
				float m = 0.f;
				for (int k = 0; k < 8; k++)
					run(0.05f), m = std::fmax(m, A->trackPeak[t]);
				A->key(7, false);
				run(4.f);
				A->trackPeak[t] = 0.f;
				run(0.1f);
				printf("%s%.2f", i ? " " : (t == 1 ? "\nbass " : t == 2 ? "\nmel  " : "\npad  "), m);
				CHECK(m > 0.03f, "track %d engine %d sound %d silent", t, e, i);
				CHECK(A->trackPeak[t] < 0.02f, "track %d engine %d sound %d hangs (%.3f)", t, e, i, A->trackPeak[t]);
				A->turn(E_ALGO, 1);
			}
		}
	printf("\n");
	// lock, undo, key, steps
	A->track = 1, A->button(B_LFO, true);
	hh::Pattern before = A->s.pat;
	A->newAll();
	CHECK(!memcmp(before.bass, A->s.pat.bass, sizeof before.bass), "LOCK does not hold the bass");
	CHECK(memcmp(before.drum, A->s.pat.drum, sizeof before.drum), "NEW ALL left the drums");
	A->undo();
	CHECK(!memcmp(before.drum, A->s.pat.drum, sizeof before.drum), "UNDO does not bring the drums back");
	A->button(B_LFO, true);
	A->track = 0, A->voice = 0, A->bar = 1, A->page = P_STEPS;
	bool was = A->base.drum[0][16 + 3].vel > 0.f;
	A->toggleStep(3), run(0.01f);
	CHECK((A->base.drum[0][19].vel > 0.f) != was, "a step does not switch");
	int8_t root = (int8_t) A->s.pat.bar[0].root;
	A->setKey(0);
	CHECK(A->s.pat.bar[0].root == (root + 3) % 12, "the key does not move the chords");
	A->save(2), A->setStyle(40), A->load(2);
	CHECK(A->s.pat.drum[0][19].vel == A->slot[2].s.pat.drum[0][19].vel && A->s.set.style != 40, "LOAD");
	// song
	A->setStyle(18), A->page = P_SONG, A->turn(E_K1, -20), A->turn(E_K4, 1), A->button(B_PLAY, true);
	A->s.bpm = 200.f;
	int seen = 0, last = -1;
	for (int i = 0; i < 1400; i++) {
		run(0.1f);
		if (A->songRow != last)
			last = A->songRow, seen++;
	}
	CHECK(seen >= A->s.rows, "the song stays in row %d (%d seen)", last, seen);
	// anything at random
	srand(3);
	for (int i = 0; i < 30000; i++) {
		int r = rand();
		if (r % 3 == 0)
			A->turn(r / 3 % 7, r / 21 % 9 - 4);
		else if (r % 3 == 1)
			A->button(r / 3 % NUM_BUTTONS, r / 50 % 2);
		else
			A->key(r / 3 % KEYS, r / 100 % 2);
		Lv l = run(0.004f);
		if (l.pk > 1.f) {
			CHECK(false, "random: peak %.2f", l.pk);
			break;
		}
	}
	// the load
	auto t0 = std::chrono::steady_clock::now();
	delete A;
	A = new App;
	A->init(44100.f, 9);
	A->button(B_PLAY, true);
	float L[BLOCK], R[BLOCK];
	for (int e = 0; e < 2; e++) {
		for (int t = 0; t < NT; t++)
			A->page = P_SOUND, A->track = t, A->sub = 0, A->turn(E_K1, e ? 1 : -1);
		run(1.f);
		t0 = std::chrono::steady_clock::now();
		for (int i = 0; i < 44100 * 20 / BLOCK; i++)
			A->render(L, R);
		printf("engines %d: %.0f ns a sample on this computer\n", e, std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - t0).count() / (44100. * 20));
	}
	printf("App %zu KB (screen %zu, slots %zu, undo and patterns %zu)\n", sizeof(App) / 1024, sizeof A->fb / 1024, sizeof A->slot / 1024, (sizeof(App) - sizeof A->fb - sizeof A->slot) / 1024);
	if (argc > 1) {
		delete A;
		A = new App;
		A->init(44100.f, 11);
		A->button(B_PLAY, true);
		run(1.f);
		int pg = 0;
		for (int b : {B_HOME, B_SEL, B_SEQ, B_GLO, B_ARP, B_ENV, B_FX, B_SAVE}) {
			A->button(b, true), run(0.2f);
			if (b == B_SAVE)
				A->save(0), run(2.f);
			shot(dir + "p" + std::to_string(pg++) + ".ppm");
		}
		A->button(B_ENV, true), A->track = 0, run(1.f), shot(dir + "p8.ppm");
		A->turn(E_K1, 1), run(1.f), shot(dir + "p9.ppm");
		A->button(B_SEQ, true), run(.3f), shot(dir + "p10.ppm");
		A->track = 2, A->button(B_SEL, true), run(.3f), shot(dir + "p11.ppm");
		int demo[] = {18, 5, 22, 42, 52, 61};
		for (int e = 0; e < 2; e++) {
			for (int t = 0; t < NT; t++)
				A->page = P_SOUND, A->track = t, A->sub = 0, A->turn(E_K1, e ? 1 : -1);
			keep = true;
			for (int d : demo)
				A->setStyle(d), run(6.f);
			keep = false;
			wav(dir + (e ? "drumx_beben_funke.wav" : "splitter_fm6.wav"));
		}
	}
	printf(fails ? "%d FAILED\n" : "all right\n", fails);
	return fails != 0;
}
