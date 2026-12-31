// MOSAIK's engine without Rack: known notes in, the same notes on the keys; no clicks, in tune, no silence.
//   g++ -O2 -std=c++17 test/engine_test.cpp src/MosaikDsp.cpp -o test/engine_test && test/engine_test
#define _USE_MATH_DEFINES
#include "../src/MosaikDsp.hpp"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
using namespace mosaik;
static int bad = 0;
#define CHECK(c, ...) do { bool ok_ = (c); std::printf("%s ", ok_ ? "ok  " : "FAIL"); std::printf(__VA_ARGS__); std::puts(""); bad += !ok_; } while (0)
static float hz(float m) { return 440.f * std::pow(2.f, (m - 69) / 12); }
static void tone(Audio& a, double at, double len, float midi, float amp, bool vib = false) {
	size_t i0 = (size_t) (at * a.sr), n = (size_t) (len * a.sr);
	double ph = 0;
	for (size_t i = 0; i < n && i0 + i < a.frames(); i++) {
		double t = i / a.sr;
		ph += hz(midi + (vib ? 0.25f * std::sin(2 * M_PI * 5.5 * t) : 0)) / a.sr;
		float s = 0;
		for (int h = 1; h <= 8; h++)
			s += std::sin(2 * M_PI * ph * h) / h;
		float e = std::min(1.0, t / 0.01) * std::min(1.0, (len - t) / 0.03);
		a.L[i0 + i] += amp * s * e, a.R[i0 + i] += amp * s * e;
	}
}
static void drum(Audio& a, double at, float amp) {
	size_t i0 = (size_t) (at * a.sr);
	for (size_t i = 0; i < a.sr * 0.12 && i0 + i < a.frames(); i++) {
		float s = amp * (rand() / (float) RAND_MAX * 2 - 1) * std::exp(-(float) i / (0.03f * a.sr));
		a.L[i0 + i] += s, a.R[i0 + i] += s;
	}
}
static Audio make(double sec, float sr = 44100) {
	Audio a;
	a.sr = sr, a.L.assign((size_t) (sec * sr), 0.f), a.R = a.L;
	return a;
}
static std::shared_ptr<Keys> run(const Audio& a, float fine = 0.5f, std::vector<int64_t> j = {}) {
	auto t0 = std::chrono::steady_clock::now();
	auto k = cut(analyse(std::make_shared<Audio>(a), j), fine);
	std::printf("     %.0f s of audio: %d slices, %d with a note, %d keys, %s, %.2f s\n", a.frames() / a.sr, (int) k->slices.size(), k->used,
	            k->keysUsed, keyName(k->tonic).c_str(), std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
	return k;
}
/** The pitch of what the player gives. */
static float heard(const std::vector<float>& x, float sr) {
	Audio a;
	a.sr = sr, a.L = x, a.R = x;
	auto an = analyse(std::make_shared<Audio>(a), {});
	std::vector<float> p;
	for (float m : an->midi)
		if (m > 0)
			p.push_back(m);
	if (p.empty())
		return -1;
	std::sort(p.begin(), p.end());
	return p[p.size() / 2];
}
int main() {
	{
		std::puts("a melody, 8 notes with pauses");
		Audio a = make(5);
		int nt[8] = {57, 60, 64, 62, 60, 57, 55, 69};
		for (int i = 0; i < 8; i++)
			tone(a, 0.1 + i * 0.6, 0.45, nt[i] + 0.2f, 0.15f, i % 2);
		auto k = run(a);
		CHECK((int) k->slices.size() == 8, "8 slices");
		bool all = k->slices.size() == 8;
		for (int i = 0; i < 8 && all; i++)
			all = k->slices[i].note == nt[i] && std::fabs(k->slices[i].pitch - nt[i] - 0.2f) < 0.12f;
		CHECK(all, "every slice on its key, cents right");
		CHECK(k->key[60].size() == 2 && k->key[57].size() == 2, "two slices share a key");

		Player pl;
		pl.setRate(48000);
		pl.setKeys(k);
		Controls c;
		c.s = 1.f, c.a = 0.005f;
		for (float want : {60.f, 62.f, 66.f, 53.f}) { // there, there, borrowed from 64, borrowed from 55
			pl.on(0, want, 1, c);
			std::vector<float> o;
			float mx = 0, last = 0, jump = 0;
			for (int i = 0; i < 48000 * 3; i++) {
				float l, r;
				pl.process(c, l, r);
				o.push_back(l);
				mx = std::max(mx, std::fabs(l)), jump = std::max(jump, std::fabs(l - last)), last = l;
			}
			float p = heard(o, 48000), tail = 0;
			for (size_t i = o.size() - 4800; i < o.size(); i++)
				tail = std::max(tail, std::fabs(o[i]));
			CHECK(std::fabs(p - want) < 0.12f, "HOLD plays %.0f: heard %.2f", want, p);
			CHECK(tail > mx * 0.5f, "… still there after 3 s (peak %.2f, end %.2f)", mx, tail);
			// the saw-like tone itself jumps by about its peak x 0.5 per sample at most
			CHECK(jump < mx * 0.75f, "… no click (largest step %.2f of the peak)", jump / mx);
			pl.off(0);
			for (int i = 0; i < 48000; i++) {
				float l, r;
				pl.process(c, l, r);
			}
			CHECK(pl.idle(), "… silent after the release");
		}
		c.reach = 0;
		Picker pk;
		Choice ch = pk.pick(*k, 66, 0, 0, 0);
		CHECK(ch.moved && k->key[(int) ch.target].size(), "MAX TRANSP 0: an own note instead (%.0f)", ch.target);
		ch = pk.pick(*k, 66, 0, 0, 1 << 9);
		CHECK(((int) ch.target) % 12 == 9, "… one of the chord (A: %.0f)", ch.target);
		CHECK(pk.pick(*k, 60, 0, 4, 0).slice == pk.pick(*k, 60, 0, 4, 0).slice, "VARIETY 0: always the same slice");
		CHECK(pk.pick(*k, 60, 1, 4, 0).slice != pk.pick(*k, 60, 1, 4, 0).slice, "VARIETY 1: they take turns");
		c.hold = false, c.noDecay = true;
		pl.on(1, 60, 1, c);
		pl.off(1);
		int n = 0;
		while (!pl.idle() && n < 480000) {
			float l, r;
			pl.process(c, l, r);
			n++;
		}
		CHECK(n > 48000 * 0.35 && n < 48000 * 0.6, "SHOT runs through once (%.2f s)", n / 48000.f);
		c.hold = true;
		float l, r;
		for (int i = 0; i < 40; i++) {
			pl.on(i % 16, 55.f + i % 16, 1, c);
			for (int j = 0; j < 50; j++)
				pl.process(c, l, r);
		}
		for (int i = 0; i < 400; i++)
			pl.process(c, l, r);
		CHECK(pl.sounding() == 8, "POLY: 8 voices (%d)", pl.sounding());
		c.poly = false;
		pl.on(3, 60, 1, c), pl.on(4, 64, 1, c);
		for (int i = 0; i < 400; i++)
			pl.process(c, l, r);
		CHECK(pl.sounding() == 1, "MONO: one voice");
	}
	{
		std::puts("legato: notes without a new attack");
		Audio a = make(3);
		tone(a, 0.1, 0.8, 60, 0.15f), tone(a, 0.88, 0.8, 63, 0.15f), tone(a, 1.66, 0.8, 67, 0.15f);
		auto k = run(a, 0.2f);
		CHECK(!k->key[60].empty() && !k->key[63].empty() && !k->key[67].empty(), "C, D# and G found");
	}
	{
		std::puts("noise bursts only");
		Audio a = make(4);
		for (int i = 0; i < 8; i++)
			drum(a, 0.1 + i * 0.45, 0.6f);
		auto k = run(a);
		CHECK(k->used <= 2, "drums are left out (%d of %d kept)", k->used, (int) k->slices.size());
	}
	{
		std::puts("chords with drums");
		Audio a = make(8);
		int root[4] = {48, 53, 55, 57};
		for (int i = 0; i < 8; i++) {
			for (int t : {0, 4, 7, 12})
				tone(a, i, 0.95, root[i % 4] + 12 + t, 0.06f);
			drum(a, i, 0.3f), drum(a, i + 0.5, 0.3f);
		}
		auto k = run(a);
		int inChord = 0;
		for (const Slice& s : k->slices)
			if (s.note >= 0) {
				int rel = (s.note - root[((int) ((s.a + s.b) / 2 / a.sr)) % 4] + 120) % 12;
				inChord += rel == 0 || rel == 4 || rel == 7;
			}
		CHECK(k->used >= 6 && inChord >= k->used * 0.8, "notes of the chord (%d of %d)", inChord, k->used);
	}
	{
		std::puts("edge cases");
		Audio a = make(0.5);
		CHECK(run(a)->used == 0, "silence");
		Audio s = make(0.02);
		CHECK(run(s)->used == 0, "20 ms");
		Audio b = make(1, 48000), c2 = make(1, 22050);
		tone(b, 0, 1, 60, 0.2f), tone(c2, 0, 1, 60, 0.2f);
		int64_t j = (int64_t) b.frames();
		append(b, c2);
		auto k = run(b, 0.f, {j});
		CHECK(k->slices.size() == 2 && k->key[60].size() == 2, "two files, other rates, cut at the joint");
	}
	{
		std::puts("a song's length");
		Audio a = make(240);
		for (int i = 0; i < 480; i++)
			tone(a, i * 0.5, 0.45, 50 + (i * 7) % 24, 0.15f);
		auto k = run(a);
		CHECK(k->keysUsed == 24, "24 keys");
	}
	std::printf("%d failed\n", bad);
	return bad;
}
