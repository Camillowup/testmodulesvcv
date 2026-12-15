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
#include <cstdio>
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

/** fopen with a UTF-8 path (on Windows through the wide API, so folders like "Äthiopien" work). */
std::FILE* openUtf8(const std::string& path, const char* mode);

/** A WAV file (stereo; bits 24: PCM, 32: float) of the frames from..to. */
bool writeWav(const std::string& path, const Audio& a, size_t from, size_t to, int bits);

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
enum Find { F_GROOVE, F_BREAK, F_MUSIC, F_ANY, F_VOCAL, F_NODRUMS, F_BASS, NUM_FIND };
enum Drum { D_KICK, D_SNARE, D_HAT, NUM_DRUMS };

struct Place {
	int beat = 0;      // the first beat (a downbeat)
	float score = 0.f;
};

/** A part of the song (verse, chorus …): bars [startBar, endBar) of Analysis::barBeat; parts alike share a label. */
struct Part {
	int startBar = 0, endBar = 0;
	int label = 0; // 0: A, 1: B …
};

/** Note names, and the name of a chord or key: 0..11 major, 12..23 minor (C, C#, D, Eb … B). */
extern const char* const NOTE_NAMES[12];
std::string chordName(int c);  // "Am", "Eb"; "" for -1
std::string keyName(int k);    // "A MIN", "EB MAJ"; "" for -1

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
	// ---- the song's form and harmony (2.2; for the display now, for GENRA CHOP later)
	std::vector<int> barBeat;             // the first beat of each whole bar (downbeats with 4 beats after them)
	std::vector<std::vector<float>> barChroma; // per bar: the 12 pitch classes (sum 1)
	std::vector<int> barChord;            // per bar: chord (see chordName), -1 none
	int key = -1;                         // see keyName
	std::vector<Part> parts;
	int chorusLabel = -1;                 // the label that is likely the chorus (a guess), -1 none
	int partCount() const { return (int) parts.size(); }
	/** The bar holding the beat b (the last bar starting at or before it), -1 none. */
	int barOfBeat(int b) const;
	/** The part holding the beat b, -1 none. */
	int partOfBeat(int b) const;
	/** The bar at a source position (samples), -1 none. */
	int barAt(double samplePos) const;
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
	/** The loop's own tempo at the source's sample rate. */
	double bpm(double sr) const { return length() > 1 ? 60.0 * sr * 4.0 * bars / length() : 100.0; }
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
/** A loop of `bars` bars starting at the record's beat `beat`, the record read at `tf` times its tempo: 0.5 (half time:
 *  a loop beat is two of the record's), 1, 2 (double time: a loop beat is half of one). */
bool makeLoopT(const Analysis& an, int beat, int bars, float tf, Loop& out);
/** The tempo reading (0.5, 1, 2) that brings the record nearest to `target` BPM (1 without a target). */
float autoTempo(float recordBpm, float target);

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

// ------------------------------------------------------------------------------------------------ COLOR
/** The state-variable filter of Andrew Simper (TPT): low and high pass at once, stable while it moves. */
struct Svf {
	float ic1 = 0.f, ic2 = 0.f;
	void reset() { ic1 = ic2 = 0.f; }
	inline void process(float x, float g, float k, float& lp, float& hp) {
		float a1 = 1.f / (1.f + g * (g + k)), a2 = g * a1, a3 = g * a2;
		float v3 = x - ic2;
		float v1 = a1 * ic1 + a2 * v3;
		float v2 = ic2 + a2 * ic1 + a3 * v3;
		ic1 = 2.f * v1 - ic1;
		ic2 = 2.f * v2 - ic2;
		lp = v2;
		hp = x - k * v1 - v2;
	}
};

/** FILTER (DJ: left low pass, right high pass, the middle off), DRIVE (tape), CRUSH (old samplers), PUNCH (compressor).
 *  Knobs 0..1; FILTER 0.5 and the others 0 do nothing. Stereo, samples about ±1. */
struct Color {
	float sr = 0.f;
	Svf svf[2];
	float fx = 0.5f, fg = 0.f, fk = 1.4f; // the filter, smoothed
	float filterMix = 0.f;
	// CRUSH
	double holdPh = 0.0;
	float held[2] = {0.f, 0.f};
	Biquad smooth[2][2], pre[2][2], low[2];
	float smoothFor = -1.f, lowFor = -1.f;
	// PUNCH
	float env = 0.f, gr = 1.f;
	void setup(float sampleRate) {
		if (sampleRate == sr)
			return;
		sr = sampleRate;
		for (auto& f : svf)
			f.reset();
		smoothFor = -1.f, lowFor = -1.f;
	}
	void process(float& l, float& r, float filter, float drive, float crush, float punch) {
		float* x[2] = {&l, &r};
		// ---- FILTER
		fx += (filter - fx) * (1.f - std::exp(-1.f / (0.01f * sr)));
		float d = fx - 0.5f;
		if (std::fabs(d) > 0.01f) {
			bool high = d > 0.f;
			float t = std::min(1.f, (std::fabs(d) - 0.01f) / 0.49f);
			// low pass from 20 kHz down to 120 Hz, high pass from 20 Hz up to 4 kHz (exponential)
			float fc = high ? 20.f * std::pow(200.f, t) : 20000.f * std::pow(120.f / 20000.f, t);
			fc = std::min(fc, sr * 0.45f);
			float g = std::tan((float) M_PI * fc / sr);
			float k = 1.4f - 0.9f * std::min(1.f, t * 1.5f); // more resonance the further it goes
			for (int c = 0; c < 2; c++) {
				float lp, hp;
				svf[c].process(*x[c], g, k, lp, hp);
				float y = high ? hp : lp;
				// fade in over the first bit of the turn, so leaving the middle does not click
				float w = std::min(1.f, (std::fabs(d) - 0.01f) / 0.03f);
				*x[c] = *x[c] + (y - *x[c]) * w;
			}
		} else {
			for (int c = 0; c < 2; c++) {
				float lp, hp;
				svf[c].process(*x[c], 1.f, 1.4f, lp, hp); // keep the filter warm
			}
		}
		// ---- DRIVE: tape-like saturation, the level stays about where it was
		if (drive > 0.002f) {
			float g = 1.f + 9.f * drive * drive;
			float comp = 0.3f / std::tanh(0.3f * g);
			for (int c = 0; c < 2; c++) {
				float v = *x[c] * g;
				float y = std::tanh(v);
				*x[c] = *x[c] + (y * comp - *x[c]) * std::min(1.f, drive * 4.f);
			}
		}
		// ---- CRUSH (2.2, warmer): like the old samplers - a filter before the lower rate (fewer mirrored highs), fewer
		// bits, the output filter after it, a little saturation, and the low end kept, so it gets darker and grittier
		// instead of thin. 0..0.5: 16 bit 44 kHz .. 12 bit 26 kHz (SP-1200), 0.5..1: down to 7 bit 9 kHz.
		if (crush > 0.002f) {
			float bits = crush < 0.5f ? 16.f - 4.f * (crush / 0.5f) : 12.f - 5.f * ((crush - 0.5f) / 0.5f);
			float rate = crush < 0.5f ? sr + (26040.f - sr) * (crush / 0.5f) : 26040.f * std::pow(9000.f / 26040.f, (crush - 0.5f) / 0.5f);
			rate = std::min(rate, sr);
			float fc = std::min(sr * 0.45f, rate * 0.42f);
			if (std::fabs(fc - smoothFor) > 1.f) {
				smoothFor = fc;
				for (int c = 0; c < 2; c++) {
					pre[c][0].lp(fc, sr, 0.54), pre[c][1].lp(fc, sr, 1.31);
					smooth[c][0].lp(fc * 0.9f, sr, 0.54), smooth[c][1].lp(fc * 0.9f, sr, 1.31);
				}
			}
			if (lowFor != sr) {
				lowFor = sr;
				for (int c = 0; c < 2; c++)
					low[c].lp(140, sr);
			}
			float steps = std::pow(2.f, bits - 1.f);
			float in[2];
			for (int c = 0; c < 2; c++)
				in[c] = pre[c][1].process(pre[c][0].process(*x[c]));
			holdPh += rate / sr;
			if (holdPh >= 1.0) {
				holdPh -= std::floor(holdPh);
				for (int c = 0; c < 2; c++) {
					float v = std::tanh(in[c] * 1.3f) / 1.3f * 1.15f; // the converter's soft edge
					held[c] = std::round(v * steps) / steps;
				}
			}
			float mix = std::min(1.f, crush * 5.f);
			float keep = 0.22f * std::min(1.f, crush * 2.f); // the dry low end under it
			for (int c = 0; c < 2; c++) {
				float y = smooth[c][1].process(smooth[c][0].process(held[c]));
				float lo = low[c].process(*x[c]);
				float wet = y + lo * keep;
				*x[c] = *x[c] + (wet - *x[c]) * mix;
			}
		}
		// ---- PUNCH: a compressor that lets the attack through (10 ms) and holds the loop together
		if (punch > 0.002f) {
			float lvl = std::max(std::fabs(l), std::fabs(r));
			float aAtt = 1.f - std::exp(-1.f / (0.010f * sr)), aRel = 1.f - std::exp(-1.f / (0.120f * sr));
			env += (lvl - env) * (lvl > env ? aAtt : aRel);
			float thrDb = -4.f - 26.f * punch, ratio = 1.f + 5.f * punch;
			float eDb = 20.f * std::log10(env + 1e-6f);
			float over = eDb - thrDb;
			float redDb = over > 0.f ? over * (1.f - 1.f / ratio) : 0.f;
			float makeDb = -thrDb * (1.f - 1.f / ratio) * 0.75f;
			float target = std::pow(10.f, (makeDb - redDb) / 20.f);
			gr += (target - gr) * (1.f - std::exp(-1.f / (0.002f * sr)));
			l *= gr, r *= gr;
			// a soft ceiling after the makeup
			l = std::tanh(l), r = std::tanh(r);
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
