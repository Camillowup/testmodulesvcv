// SPDX-License-Identifier: GPL-3.0-only
// KISTE – the sound of the crate digger (no Rack in here, so test/kiste_test.cpp can run it on its own):
//   decode   MP3 / FLAC / WAV (dr_libs) into float stereo
//   analyse  onsets in three bands, tempo, beats (dynamic programming), downbeats, loop places for GROOVE / BREAK /
//            MUSIC / ANY, the drum hits of a loop and one KICK / SNARE / HAT taken out of the record
//   play     a loop of 1, 2 or 4 bars driven by a position in 16ths (from the clock or GENRA): REPITCH (like a record
//            player), STRETCH (Signalsmith, rendered off the audio thread), SLICE (each 16th jumps, no stretching),
//            FREE (the record's own tempo); the DJ isolator EQ, vinyl noise
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <random>
#include <string>
#include <vector>

#ifndef M_PI // (not in strict C++11, as with MinGW)
#define M_PI 3.14159265358979323846
#endif

namespace kiste {

// ------------------------------------------------------------------------------------------------ audio
struct Audio {
	std::vector<float> L, R; // R empty: mono
	float sr = 44100.f;
	size_t frames() const { return L.size(); }
	float at(int ch, size_t i) const { return (ch == 1 && !R.empty()) ? R[i] : L[i]; }
};

/** MP3, FLAC or WAV (by the file's first bytes; the extension as a hint). At most maxSeconds. */
bool decodeFile(const std::string& path, Audio& out, std::string& err, double maxSeconds = 900.0);

// ------------------------------------------------------------------------------------------------ filters
struct Biquad {
	double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
	void lp(double f, double sr, double q = 0.7071) { set(f, sr, q, false); }
	void hp(double f, double sr, double q = 0.7071) { set(f, sr, q, true); }
	void set(double f, double sr, double q, bool high) {
		double w = 2 * M_PI * std::min(f, sr * 0.45) / sr, c = std::cos(w), s = std::sin(w), al = s / (2 * q);
		double a0 = 1 + al;
		if (high) {
			b0 = (1 + c) / 2 / a0, b1 = -(1 + c) / a0, b2 = (1 + c) / 2 / a0;
		} else {
			b0 = (1 - c) / 2 / a0, b1 = (1 - c) / a0, b2 = (1 - c) / 2 / a0;
		}
		a1 = -2 * c / a0, a2 = (1 - al) / a0;
	}
	inline float process(float x) {
		double y = b0 * x + z1;
		z1 = b1 * x - a1 * y + z2;
		z2 = b2 * x - a2 * y;
		return (float) y;
	}
	void reset() { z1 = z2 = 0; }
};

/** Linkwitz-Riley 4th order: two Butterworth 2nd-order sections. */
struct LR4 {
	Biquad a, b;
	void lp(double f, double sr) { a.lp(f, sr), b.lp(f, sr); }
	void hp(double f, double sr) { a.hp(f, sr), b.hp(f, sr); }
	inline float process(float x) { return b.process(a.process(x)); }
};

// ------------------------------------------------------------------------------------------------ analysis
enum Find { F_GROOVE, F_BREAK, F_MUSIC, F_ANY, NUM_FIND };
enum Drum { D_KICK, D_SNARE, D_HAT, NUM_DRUMS };

struct Place {
	int beat = 0;      // the first beat (a downbeat)
	float score = 0.f;
};

struct Analysis {
	int hop = 512;
	float sr = 44100.f;
	// per hop
	std::vector<float> fLow, fMid, fHigh; // onset strength per band (positive log difference)
	std::vector<float> eLow, eMid, eHigh; // energy per band
	std::vector<float> nov;               // the combined onset strength
	float bpm = 0.f;
	std::vector<double> beats; // in source samples
	int downPhase = 0;         // beats[i] with (i - downPhase) % 4 == 0 are downbeats
	std::vector<Place> places[3][NUM_FIND]; // per BARS (1, 2, 4) and FIND
	float globalE = 1e-9f;
	bool ok = false;
	double hopOf(double samplePos) const { return samplePos / hop; }
};

inline int barsIndex(int bars) { return bars >= 4 ? 2 : bars == 2 ? 1 : 0; }

/** Everything about a record (worker thread). */
void analyse(const Audio& a, Analysis& an);

struct Hits {
	// per 16th of the loop: bit d set: drum d hits there
	std::vector<uint8_t> steps;
	// the place of the strongest hit of each drum (source samples; -1: none)
	double best[NUM_DRUMS] = {-1, -1, -1};
};
/** The drum hits of the loop starting at beat b, `bars` long; sens 0..1 (more: more hits). */
void findHits(const Analysis& an, int b, int bars, float sens, Hits& out);

/** One drum cut out of the record at a place (source samples), as a one-shot. */
void cutOneShot(const Audio& a, double at, int drum, std::vector<float>& L, std::vector<float>& R);

// ------------------------------------------------------------------------------------------------ playing
/** A loop: the source positions of its beats (4 * bars + 1 of them, the last one is the end). */
struct Loop {
	std::vector<double> beatPos;
	int bars = 1;
	int beat = 0; // its first beat in the analysis
	double start() const { return beatPos.front(); }
	double end() const { return beatPos.back(); }
	double length() const { return end() - start(); }
	/** The source position at p 16ths into the loop (0 .. 16 * bars); offset in beats (START). */
	double srcAt(double p, double offsetBeats) const {
		int n = (int) beatPos.size() - 1;
		double b = p / 4.0 + offsetBeats;
		double avg = length() / n;
		if (b < 0)
			return start() + b * avg;
		if (b >= n)
			return end() + (b - n) * avg;
		int i = (int) b;
		return beatPos[i] + (b - i) * (beatPos[i + 1] - beatPos[i]);
	}
};

bool makeLoop(const Analysis& an, int beat, int bars, Loop& out);

/** Cubic (Hermite) read of the source at a fractional position; 0 outside. */
inline float readAt(const std::vector<float>& v, double pos) {
	long i = (long) std::floor(pos);
	if (i < 1 || i + 2 >= (long) v.size())
		return (i >= 0 && i < (long) v.size()) ? v[i] : 0.f;
	float t = (float) (pos - i);
	float xm = v[i - 1], x0 = v[i], x1 = v[i + 1], x2 = v[i + 2];
	float c1 = 0.5f * (x1 - xm), c2 = xm - 2.5f * x0 + 2.f * x1 - 0.5f * x2, c3 = 0.5f * (x2 - xm) + 1.5f * (x0 - x1);
	return ((c3 * t + c2) * t + c1) * t + x0;
}

/** STRETCH (and REPITCH with PITCH): the loop rendered to `outLen` source samples, transposed by `semis` (worker). */
bool renderStretched(const Audio& a, const Loop& lp, double offsetBeats, double outLen, double semis, Audio& out);

/** The DJ isolator: LOW / MID / HIGH (0..1, 0.5 = 0 dB, 0 = gone, 1 = +6 dB) and three kills; stereo. */
struct Isolator {
	LR4 lo[2], hiA[2], mi[2], hiB[2];
	float g[3] = {1, 1, 1};
	float sr = 0;
	void setup(float sampleRate) {
		if (sampleRate == sr)
			return;
		sr = sampleRate;
		for (int c = 0; c < 2; c++) {
			lo[c].lp(250, sr), hiA[c].hp(250, sr);
			mi[c].lp(2500, sr), hiB[c].hp(2500, sr);
		}
	}
	static float gainOf(float knob) {
		knob = std::max(0.f, std::min(1.f, knob));
		return knob < 0.5f ? (knob / 0.5f) * (knob / 0.5f) : 1.f + (knob - 0.5f) * 2.f; // 1.0 at the top: +6 dB
	}
	/** target gains (with kills) smoothed over ~5 ms */
	void process(float& l, float& r, const float target[3]) {
		float k = 1.f - std::exp(-1.f / (0.005f * sr));
		for (int i = 0; i < 3; i++)
			g[i] += (target[i] - g[i]) * k;
		float* x[2] = {&l, &r};
		for (int c = 0; c < 2; c++) {
			float in = *x[c];
			float low = lo[c].process(in), rest = hiA[c].process(in);
			float mid = mi[c].process(rest), high = hiB[c].process(rest);
			*x[c] = low * g[0] + mid * g[1] + high * g[2];
		}
	}
};

/** VINYL: hiss and crackle. */
struct Vinyl {
	std::mt19937 rng{1234};
	std::uniform_real_distribution<float> u{0.f, 1.f};
	Biquad hissF[2], clickF[2];
	float click[2] = {0, 0}, sr = 0;
	void setup(float sampleRate) {
		if (sampleRate == sr)
			return;
		sr = sampleRate;
		for (int c = 0; c < 2; c++)
			hissF[c].lp(6000, sr), clickF[c].hp(900, sr);
	}
	void process(float& l, float& r, float amount) {
		if (amount <= 0.001f)
			return;
		float* x[2] = {&l, &r};
		for (int c = 0; c < 2; c++) {
			float n = u(rng) * 2.f - 1.f;
			float hiss = hissF[c].process(n) * 0.025f * amount;
			if (u(rng) < amount * amount * 40.f / sr)
				click[c] = (u(rng) * 2.f - 1.f) * (0.2f + 0.6f * u(rng)) * amount;
			float cl = clickF[c].process(click[c]);
			click[c] *= 0.6f;
			*x[c] += hiss + cl;
		}
	}
};

/** A one-shot player (the record's KICK / SNARE / HAT). */
struct OneShot {
	std::vector<float> L, R;
	float srcSr = 44100.f;
	double pos = -1;
	void trigger() { pos = 0; }
	void process(float& l, float& r, float engineSr, float gain) {
		if (pos < 0 || L.empty())
			return;
		l += readAt(L, pos) * gain;
		r += readAt(R.empty() ? L : R, pos) * gain;
		pos += srcSr / engineSr;
		if (pos >= L.size() - 2)
			pos = -1;
	}
};

} // namespace kiste
