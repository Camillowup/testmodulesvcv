// GENRA PLAY: a copy of Genra-for-Vcv shared/src/splitter/SplitterDsp.hpp, but for the gain in build().
// SPDX-License-Identifier: GPL-3.0-only
// SPLITTER's sound: fractal drums (8 Dec 2026). Our own algorithm, after the idea of the app Fractal Bits (no code of
// it): every voice has a seed. The seed picks a Julia set (a point c near the edge of the Mandelbrot set); what the
// set looks like (how much is inside, how rough its edge is, where an orbit wanders) sets the parameters of a small
// drum synth (tone with pitch sweep and FM, filtered noise, metallic squares, click, claps' bursts, drive, crush).
// The picture on the panel is the same Julia set the sound comes from.
// ROLE: the numbers are steered into the range of the voice's role (a kick stays a kick). FREE: anything goes.
// No Rack here (std only): tested on its own by chop/test/splitter_test.cpp.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>

namespace splitter {

static const int NV = 8;
enum Role { KICK, SNARE, CLAP, RIM, CHAT, OHAT, TOM, PERC };
static const float PI = 3.14159265358979f;
static const uint32_t SEED_MAX = 16777215u; // seeds are params: exact in a float up to 2^24

inline uint32_t hash32(uint32_t x) {
	x ^= x >> 16;
	x *= 0x7feb352du;
	x ^= x >> 15;
	x *= 0x846ca68bu;
	x ^= x >> 16;
	return x;
}
inline float h01(uint32_t x) { return (float) (hash32(x) >> 8) * (1.f / 16777216.f); }
/** A voice's seed in a set: from the set's seed and the voice. */
inline uint32_t voiceSeed(uint32_t set, int v) { return hash32(set * 9 + (uint32_t) v * 0x9e3779b9u + 17u) & SEED_MAX; }

/** The Julia set of a seed: c on (or close to) the edge of the main cardioid or of the period-2 bulb, where the sets
 * are richest. morph (0..1) walks c along the edge: the same character, another variant. */
inline void juliaC(uint32_t seed, float morph, float& cr, float& ci) {
	float a = h01(seed * 3u + 1u), b = h01(seed * 3u + 2u), k = h01(seed * 3u + 3u);
	float th = 2.f * PI * (a + morph * 0.18f);
	if (k < 0.72f) {
		float s = 1.f + (b - 0.5f) * 0.10f;
		cr = s * (0.5f * std::cos(th) - 0.25f * std::cos(2.f * th));
		ci = s * (0.5f * std::sin(th) - 0.25f * std::sin(2.f * th));
	} else {
		float r = 0.25f * (1.f + (b - 0.5f) * 0.16f);
		cr = -1.f + r * std::cos(th);
		ci = r * std::sin(th);
	}
}

/** Escape value of z under z² + c: 0 (escapes at once) .. 1 (inside), smoothed. */
inline float escape(float zr, float zi, float cr, float ci, int maxIt) {
	for (int n = 0; n < maxIt; n++) {
		float r2 = zr * zr, i2 = zi * zi;
		if (r2 + i2 > 16.f) {
			float sm = (float) n + 1.f - std::log2(std::max(1.0001f, 0.5f * std::log2(r2 + i2)));
			return std::max(0.f, std::min(0.999f, sm / (float) maxIt));
		}
		zi = 2.f * zr * zi + ci;
		zr = r2 - i2 + cr;
	}
	return 1.f;
}

/** The picture: w x h escape values over the plane (zoom 1: ±1.6 wide). */
inline void picture(float cr, float ci, int w, int h, float zoom, std::vector<float>& out, int maxIt = 48) {
	out.resize((size_t) w * h);
	float sx = 3.2f / zoom, sy = sx * (float) h / (float) w;
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++)
			out[(size_t) y * w + x] = escape(-sx / 2 + sx * (x + 0.5f) / w, -sy / 2 + sy * (y + 0.5f) / h, cr, ci, maxIt);
}

/** What a Julia set looks like, in numbers. */
struct Features {
	float inside = 0.f;  // share of the plane in the set
	float esc = 0.f;     // mean escape value outside
	float rough = 0.f;   // how ragged the edge is
	float orbit[16] = {}; // where orbits wander (0..1 each)
};
inline Features features(float cr, float ci) {
	Features F;
	const int N = 20;
	std::vector<float> v;
	picture(cr, ci, N, N, 1.f, v, 40);
	int in = 0;
	float es = 0.f, ro = 0.f;
	for (int y = 0; y < N; y++)
		for (int x = 0; x < N; x++) {
			float a = v[y * N + x];
			if (a >= 1.f)
				in++;
			else
				es += a;
			if (x + 1 < N)
				ro += std::fabs(a - v[y * N + x + 1]);
			if (y + 1 < N)
				ro += std::fabs(a - v[(y + 1) * N + x]);
		}
	F.inside = (float) in / (N * N);
	F.esc = in < N * N ? es / (float) (N * N - in) : 1.f;
	F.rough = ro / (2.f * N * (N - 1));
	// orbits: from a few starts; each value from where z is (radius and angle), restarted when it runs off
	float zr = 0.13f, zi = 0.07f;
	for (int k = 0; k < 16; k++) {
		for (int j = 0; j < 3; j++) {
			float t = zr * zr - zi * zi + cr;
			zi = 2.f * zr * zi + ci;
			zr = t;
			float m = zr * zr + zi * zi;
			if (m > 4.f) {
				float s = 0.45f / std::sqrt(m);
				zr = zr * s + 0.11f * (float) (k + 1), zi = zi * s - 0.07f * (float) j;
			}
		}
		float ang = std::atan2(zi, zr) / (2.f * PI) + 0.5f;
		float val = std::sqrt(zr * zr + zi * zi) * 3.71f + ang + 0.618f * (float) k;
		F.orbit[k] = val - std::floor(val);
	}
	return F;
}

/** The drum synth's settings for one sound. */
struct Recipe {
	int role = KICK;
	float cr = 0.f, ci = 0.f;     // the Julia set (for the picture)
	float f0 = 200.f, f1 = 50.f;  // pitch: start, end (Hz)
	float pdec = 0.04f;           // pitch sweep time (s)
	float tone = 1.f;             // level of the tone
	float wave = 0.f;             // 0 sine .. 1 folded
	float fmRatio = 1.f, fmIndex = 0.f, fmDec = 0.05f;
	float noise = 0.f;            // level of the noise
	int nMode = 0;                // noise filter: 0 band, 1 high, 2 low
	float nFreq = 2000.f, nQ = 1.f, nDec = 0.1f;
	float metal = 0.f, mBase = 400.f; // six detuned squares (cymbal), through the noise filter
	float atk = 0.001f, dec = 0.3f;
	float click = 0.f;
	int bursts = 1;               // clap: hits before the tail
	float gap = 0.01f;
	float crush = 0.f;            // sample rate reduction 0..1
	float drv = 0.f;              // drive 0..1
	float gain = 1.f;             // normalises the sound's peak
};

/** What the knobs do to a sound. */
struct Mods {
	float tune = 0.f;     // semitones
	float decay = 1.f;    // × the decays
	float snap = 1.f;     // × click (0..2)
	float noise = 1.f;    // × noise and metal (0..2)
	float cutoff = 0.5f;  // 0..0.5 low pass, 0.5 off, 0.5..1 high pass
	float drive = 0.f;    // 0..1 more drive
	float bits = 0.f;     // 0 off .. 1 = 3 bits
	float crush = 0.f;    // more sample rate reduction (0..1)
};

inline float lerp(float a, float b, float t) { return a + (b - a) * t; }
inline float elerp(float a, float b, float t) { return a * std::pow(b / a, t); }
inline float cl01(float x) { return std::max(0.f, std::min(1.f, x)); }

struct Voice;
inline float measurePeak(const Recipe& r, float sr);

/** The recipe of a seed. role: the voice's role (ROLE); free: FREE mode (the seed picks the role, wider ranges). */
inline Recipe build(uint32_t seed, float morph, int role, bool free) {
	Recipe r;
	juliaC(seed, morph, r.cr, r.ci);
	Features F = features(r.cr, r.ci);
	const float* u = F.orbit;
	// the picture's character: a full set rings long, a ragged edge is noisy, fast escapes are bright
	float body = cl01(F.inside * 2.2f + 0.15f * u[13]);
	float grit = cl01((F.rough - 0.03f) * 7.f);
	float bright = cl01(1.2f - F.esc * 1.6f + 0.25f * (u[14] - 0.5f));
	auto mixu = [&](int i, float f, float w) { return cl01((1.f - w) * u[i & 15] + w * f); };
	if (free)
		role = std::min(7, (int) (u[15] * 8.f));
	r.role = role;
	float wide = free ? 1.f : 0.f;
	switch (role) {
		case KICK:
			r.f1 = elerp(38.f, free ? 90.f : 64.f, mixu(0, 1.f - body, 0.4f));
			r.f0 = r.f1 * lerp(2.5f, 9.f, u[1]);
			r.pdec = elerp(0.012f, 0.09f, mixu(2, body, 0.3f));
			r.dec = elerp(0.12f, free ? 0.9f : 0.55f, mixu(3, body, 0.5f));
			r.wave = 0.45f * u[4] * u[4];
			r.fmRatio = lerp(0.5f, 2.f, u[5]), r.fmIndex = 1.3f * u[6] * u[6], r.fmDec = elerp(0.01f, 0.08f, u[7]);
			r.noise = 0.18f * grit, r.nMode = 0, r.nFreq = elerp(800.f, 4000.f, u[8]), r.nQ = 0.8f, r.nDec = 0.03f;
			r.click = lerp(0.1f, 0.6f, u[9]);
			r.drv = 0.35f * u[10] * u[10] + 0.25f * wide * u[11];
			break;
		case SNARE:
			r.f1 = elerp(140.f, 280.f, mixu(0, bright, 0.4f));
			r.f0 = r.f1 * lerp(1.2f, 2.2f, u[1]);
			r.pdec = elerp(0.008f, 0.045f, u[2]);
			r.dec = elerp(0.06f, 0.22f, mixu(3, body, 0.4f));
			r.tone = lerp(0.35f, 0.9f, u[4]);
			r.fmRatio = lerp(1.f, 3.5f, u[5]), r.fmIndex = 2.f * u[6] * u[6], r.fmDec = 0.03f;
			r.noise = lerp(0.55f, 1.f, mixu(7, grit, 0.5f));
			r.nMode = u[8] < 0.6f ? 0 : 1;
			r.nFreq = elerp(1500.f, 7000.f, mixu(9, bright, 0.4f)), r.nQ = lerp(0.5f, 1.6f, u[10]);
			r.nDec = elerp(0.1f, 0.38f, mixu(11, body, 0.4f));
			r.click = lerp(0.2f, 0.7f, u[12]);
			r.drv = 0.25f * u[0] * u[12];
			break;
		case CLAP:
			r.tone = 0.f;
			r.noise = 1.f, r.nMode = 0;
			r.nFreq = elerp(800.f, 2600.f, mixu(0, bright, 0.5f)), r.nQ = lerp(0.9f, 3.f, u[1]);
			r.bursts = 2 + (int) (u[2] * 3.f);
			r.gap = elerp(0.006f, 0.015f, u[3]);
			r.nDec = elerp(0.09f, 0.42f, mixu(4, body, 0.5f));
			r.dec = r.nDec;
			r.metal = 0.25f * grit * u[5], r.mBase = elerp(300.f, 700.f, u[6]);
			r.click = 0.15f * u[7];
			break;
		case RIM:
			r.f1 = elerp(380.f, 1300.f, mixu(0, bright, 0.5f));
			r.f0 = r.f1 * lerp(1.f, 1.6f, u[1]);
			r.pdec = elerp(0.004f, 0.02f, u[2]);
			r.dec = elerp(0.015f, 0.07f, mixu(3, body, 0.4f));
			r.fmRatio = lerp(1.4f, 3.8f, u[4]), r.fmIndex = lerp(0.8f, 4.f, u[5]), r.fmDec = 0.02f;
			r.wave = 0.5f * u[6];
			r.noise = 0.3f * grit, r.nMode = 1, r.nFreq = elerp(2500.f, 6000.f, u[7]), r.nQ = 0.7f, r.nDec = 0.02f;
			r.click = lerp(0.4f, 0.9f, u[8]);
			break;
		case CHAT:
		case OHAT: {
			bool open = role == OHAT;
			r.tone = 0.f;
			r.metal = lerp(0.35f, 0.95f, mixu(0, grit, 0.4f));
			r.mBase = elerp(230.f, 620.f, mixu(1, bright, 0.4f));
			r.noise = lerp(0.25f, 0.8f, u[2]);
			r.nMode = 1, r.nFreq = elerp(5500.f, 11500.f, mixu(3, bright, 0.5f)), r.nQ = lerp(0.6f, 1.4f, u[4]);
			r.nDec = open ? elerp(0.12f, 0.45f, mixu(5, body, 0.5f)) : elerp(0.025f, 0.09f, mixu(5, body, 0.4f));
			r.dec = r.nDec;
			r.click = 0.1f * u[6];
			r.crush = 0.25f * u[7] * u[7] * (0.3f + grit);
			break;
		}
		case TOM:
			r.f1 = elerp(65.f, 240.f, mixu(0, bright, 0.5f));
			r.f0 = r.f1 * lerp(1.3f, 2.6f, u[1]);
			r.pdec = elerp(0.03f, 0.16f, mixu(2, body, 0.4f));
			r.dec = elerp(0.1f, 0.4f, mixu(3, body, 0.5f));
			r.wave = 0.3f * u[4];
			r.fmRatio = lerp(0.5f, 1.5f, u[5]), r.fmIndex = 0.8f * u[6] * u[6], r.fmDec = 0.05f;
			r.noise = 0.22f * u[7], r.nMode = 0, r.nFreq = elerp(500.f, 2500.f, u[8]), r.nQ = 1.f, r.nDec = 0.05f;
			r.click = lerp(0.1f, 0.5f, u[9]);
			r.drv = 0.3f * u[10] * u[10];
			break;
		default: // PERC: blips, bells, wood, zaps
			r.f1 = elerp(180.f, 2200.f, mixu(0, bright, 0.4f));
			r.f0 = r.f1 * elerp(0.6f, 4.f, u[1]);
			r.pdec = elerp(0.005f, 0.1f, u[2]);
			r.dec = elerp(0.04f, 0.45f, mixu(3, body, 0.5f));
			r.fmRatio = std::floor(lerp(1.f, 8.f, u[4])) + (u[5] < 0.4f ? 0.f : u[5] * 0.5f);
			r.fmIndex = lerp(0.f, 6.f, mixu(6, grit, 0.4f)), r.fmDec = elerp(0.01f, 0.2f, u[7]);
			r.wave = 0.6f * u[8];
			r.noise = 0.4f * u[9] * grit, r.nMode = 0, r.nFreq = elerp(1000.f, 8000.f, u[10]), r.nQ = 2.f, r.nDec = 0.04f;
			r.metal = u[11] > 0.8f ? 0.5f : 0.f, r.mBase = r.f1 * 0.5f;
			r.click = 0.3f * u[12];
			r.crush = 0.5f * u[13] * u[13];
			break;
	}
	if (free) { // FREE: wilder (more FM, crush and drive, pitches off the role's range)
		r.f0 *= elerp(0.5f, 2.f, u[12]), r.f1 *= elerp(0.6f, 1.8f, u[13]);
		r.fmIndex += 3.f * u[14] * u[14] * (r.tone > 0.f ? 1.f : 0.f);
		r.crush = std::max(r.crush, 0.6f * u[11] * u[11] * u[11]);
		r.drv = std::max(r.drv, 0.6f * u[10] * u[10]);
	}
	r.f0 = std::min(r.f0, 12000.f), r.f1 = std::min(r.f1, 9000.f);
	r.gain = 1.f; // (GENRA PLAY: whoever renders it makes it loud; measuring takes the Play's processor too long)
	return r;
}

// ------------------------------------------------------------------------------------------------ the voice
static const float M_RATIOS[6] = {1.f, 1.4471f, 1.617f, 1.9265f, 2.5028f, 2.6637f};

struct Svf { // a state variable filter (TPT): low, band, high
	float ic1 = 0.f, ic2 = 0.f, a1 = 0.f, a2 = 0.f, a3 = 0.f, k = 1.f;
	void set(float fc, float q, float sr) {
		float g = std::tan(PI * std::min(fc, sr * 0.45f) / sr);
		k = 1.f / std::max(0.3f, q);
		a1 = 1.f / (1.f + g * (g + k)), a2 = g * a1, a3 = g * a2;
	}
	void process(float v0, float& lp, float& bp, float& hp) {
		float v3 = v0 - ic2;
		float v1 = a1 * ic1 + a2 * v3;
		float v2 = ic2 + a2 * ic1 + a3 * v3;
		ic1 = 2.f * v1 - ic1, ic2 = 2.f * v2 - ic2;
		lp = v2, bp = v1, hp = v0 - k * v1 - v2;
	}
};

struct Voice {
	bool active = false;
	Recipe r;
	Mods m;
	float sr = 48000.f, t = 0.f, vel = 1.f;
	float ph = 0.f, phm = 0.f, mph[6] = {};
	uint32_t rng = 1;
	Svf nf;
	float tilt = 0.f, tiltK = 0.f;
	bool tiltHp = false, tiltOn = false;
	float hold = 0.f, holdCnt = 0.f;
	float pitchK = 1.f, decK = 1.f, endT = 1.f, drvK = 0.f, drvN = 1.f, crushK = 1.f, quant = 0.f;
	float fade = 1.f, fadeStep = 0.f; // a fade out (a retrigger, a choke)

	void start(const Recipe& rec, const Mods& mods, float v, float sampleRate) {
		r = rec, m = mods, vel = v, sr = sampleRate;
		active = true;
		t = 0.f, ph = 0.f, phm = 0.f;
		for (float& p : mph)
			p = 0.f;
		rng = 0x9e3779b9u ^ (uint32_t) (rec.f0 * 1000.f) ^ (uint32_t) (rec.nFreq * 7.f); // the same noise every hit
		nf = Svf();
		nf.set(r.nFreq * std::pow(2.f, m.tune / 24.f), r.nQ, sr);
		pitchK = std::pow(2.f, m.tune / 12.f);
		decK = std::max(0.05f, m.decay);
		float longest = std::max(r.dec, r.nDec) * decK + r.atk + (float) (r.bursts - 1) * r.gap;
		endT = std::min(6.f, longest * 7.f + 0.01f);
		float d = cl01(r.drv + m.drive);
		drvK = 1.f + d * 7.f, drvN = 1.f / std::tanh(drvK);
		crushK = 1.f + 15.f * cl01(r.crush + m.crush);
		holdCnt = 0.f;
		quant = m.bits > 0.01f ? std::pow(2.f, lerp(14.f, 2.f, cl01(m.bits))) : 0.f;
		tiltOn = std::fabs(m.cutoff - 0.5f) > 0.01f;
		tiltHp = m.cutoff > 0.5f;
		float fc = tiltHp ? 20.f * std::pow(400.f, (m.cutoff - 0.5f) * 2.f) : 20000.f * std::pow(0.01f, (0.5f - m.cutoff) * 2.f);
		tiltK = 1.f - std::exp(-2.f * PI * fc / sr);
		tilt = 0.f;
		fade = 1.f, fadeStep = 0.f;
	}
	/** Fade out over ms (a new hit takes over, or the closed hat cuts the open one). */
	void release(float ms) {
		if (active)
			fadeStep = 1.f / std::max(1.f, ms * 0.001f * sr);
	}
	float white() {
		rng ^= rng << 13, rng ^= rng >> 17, rng ^= rng << 5;
		return (float) (int32_t) rng * (1.f / 2147483648.f);
	}
	float next() {
		if (!active)
			return 0.f;
		float dt = 1.f / sr;
		float out = 0.f;
		// the tone: a sine with a pitch sweep, FM, folded
		if (r.tone > 0.f) {
			float f = (r.f1 + (r.f0 - r.f1) * std::exp(-t / r.pdec)) * pitchK;
			ph += f * dt;
			ph -= std::floor(ph);
			phm += f * r.fmRatio * dt;
			phm -= std::floor(phm);
			float idx = r.fmIndex * std::exp(-t / r.fmDec);
			float s = std::sin(2.f * PI * ph + idx * std::sin(2.f * PI * phm));
			if (r.wave > 0.f)
				s = std::sin(0.5f * PI * (1.f + 3.f * r.wave) * s);
			float env = t < r.atk ? t / r.atk : std::exp(-(t - r.atk) / (r.dec * decK));
			out += r.tone * s * env;
		}
		// noise and metal, through the filter
		float nmix = 0.f;
		float nk = cl01(m.noise * 0.5f) * 2.f;
		if (r.noise > 0.f)
			nmix += r.noise * white();
		if (r.metal > 0.f) {
			float sq = 0.f;
			for (int k = 0; k < 6; k++) {
				mph[k] += r.mBase * M_RATIOS[k] * pitchK * dt;
				mph[k] -= std::floor(mph[k]);
				sq += mph[k] < 0.5f ? 1.f : -1.f;
			}
			nmix += r.metal * sq * (1.f / 3.f);
		}
		if (nmix != 0.f) {
			float lp, bp, hp;
			nf.process(nmix, lp, bp, hp);
			float y = r.nMode == 0 ? bp * 1.6f : r.nMode == 1 ? hp : lp;
			float env;
			if (r.bursts > 1) {
				env = 0.f;
				for (int b = 0; b < r.bursts; b++) {
					float tb = t - (float) b * r.gap;
					if (tb >= 0.f)
						env = std::max(env, std::exp(-tb / (b + 1 < r.bursts ? 0.0045f : r.nDec * decK)));
				}
			} else
				env = std::exp(-t / (r.nDec * decK));
			out += y * env * nk;
		}
		// the click
		if (r.click > 0.f && t < 0.0018f)
			out += r.click * m.snap * (1.f - t / 0.0018f) * (0.6f + 0.4f * white());
		// drive, bits, crush
		if (drvK > 1.01f)
			out = std::tanh(out * drvK) * drvN;
		if (crushK > 1.01f) {
			holdCnt -= 1.f;
			if (holdCnt <= 0.f)
				holdCnt += crushK, hold = out;
			out = hold;
		}
		if (quant > 0.f)
			out = std::round(out * quant) / quant;
		if (tiltOn) {
			tilt += tiltK * (out - tilt);
			out = tiltHp ? out - tilt : tilt;
		}
		if (fadeStep > 0.f) {
			fade -= fadeStep;
			if (fade <= 0.f)
				active = false, fade = 0.f;
			out *= fade;
		}
		t += dt;
		if (t > endT)
			active = false;
		return out * r.gain * vel;
	}
};

/** The loudest sample of a sound (the knobs at rest), for the gain. */
inline float measurePeak(const Recipe& rr, float sr) {
	Recipe r = rr;
	r.gain = 1.f;
	Voice v;
	v.start(r, Mods(), 1.f, sr);
	float pk = 0.f;
	int n = (int) (sr * 0.6f);
	for (int i = 0; i < n && v.active; i++)
		pk = std::max(pk, std::fabs(v.next()));
	return pk;
}

/** The whole sound, as a sample (SAVE WAV): until it has died away (max 6 s), the peak at -1 dBFS. */
inline void render(const Recipe& r, const Mods& m, float sr, std::vector<float>& out) {
	out.clear();
	Voice v;
	v.start(r, m, 1.f, sr);
	while (v.active && out.size() < (size_t) (sr * 6.f))
		out.push_back(v.next());
	float pk = 0.f;
	for (float x : out)
		pk = std::max(pk, std::fabs(x));
	// cut the silent tail (below -70 dB of the peak)
	size_t end = out.size();
	while (end > 1 && std::fabs(out[end - 1]) < pk * 3.2e-4f)
		end--;
	out.resize(std::max<size_t>(end, 1));
	if (pk > 1e-6f)
		for (float& x : out)
			x *= 0.891f / pk;
	size_t nf = std::min<size_t>(out.size(), (size_t) (sr * 0.004f)); // a short fade at the end
	for (size_t i = 0; i < nf; i++)
		out[out.size() - 1 - i] *= (float) i / (float) nf;
}

/** A WAV file (mono, 24 bit) of the samples. */
inline bool writeWav(const char* path, const std::vector<float>& x, int sr) {
	FILE* f = std::fopen(path, "wb");
	if (!f)
		return false;
	auto u32 = [&](uint32_t v) { uint8_t b[4] = {(uint8_t) v, (uint8_t) (v >> 8), (uint8_t) (v >> 16), (uint8_t) (v >> 24)}; std::fwrite(b, 1, 4, f); };
	auto u16 = [&](uint16_t v) { uint8_t b[2] = {(uint8_t) v, (uint8_t) (v >> 8)}; std::fwrite(b, 1, 2, f); };
	uint32_t data = (uint32_t) x.size() * 3;
	std::fwrite("RIFF", 1, 4, f), u32(36 + data), std::fwrite("WAVE", 1, 4, f);
	std::fwrite("fmt ", 1, 4, f), u32(16), u16(1), u16(1), u32((uint32_t) sr), u32((uint32_t) sr * 3), u16(3), u16(24);
	std::fwrite("data", 1, 4, f), u32(data);
	for (float v : x) {
		int32_t s = (int32_t) std::lround(std::max(-1.f, std::min(1.f, v)) * 8388607.f);
		uint8_t b[3] = {(uint8_t) s, (uint8_t) (s >> 8), (uint8_t) (s >> 16)};
		std::fwrite(b, 1, 3, f);
	}
	return std::fclose(f) == 0;
}

} // namespace splitter
