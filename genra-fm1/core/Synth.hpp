// SPDX-License-Identifier: GPL-3.0-only
// GENRA FM: the slim voices. BEBEN (bass: SUB + BODY + TOP) and FUNKE (melody, pads: its eight models), cut down for the
// FM-1: no oversampling, one state variable filter per voice, envelopes and pitch once per block of 32 samples, a sine
// from a polynomial, float only (the FM-1's FPU is single precision). The full instruments are in Genra-for-Vcv.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>

namespace gfm {
static const int BLOCK = 32;
static const float PI = 3.14159265f;
inline float clampf(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
inline float wrap(float p) { return p - (float) (int) p; } // p >= 0
/** sin(2 pi p), p >= 0 */
inline float sin1(float p) {
	float x = p - (float) (int) (p + 0.5f);
	if (x > 0.25f)
		x = 0.5f - x;
	else if (x < -0.25f)
		x = -0.5f - x;
	float y = 6.2831853f * x, y2 = y * y;
	return y * (1.f - y2 * (0.16666667f - y2 * (0.00833333f - y2 * 0.00019841f)));
}
/** a soft clip */
inline float sat(float x) {
	x = clampf(x, -3.f, 3.f);
	return x * (27.f + x * x) / (27.f + 9.f * x * x);
}
inline float blep(float t, float d) {
	if (t < d) {
		t /= d;
		return t + t - t * t - 1.f;
	}
	if (t > 1.f - d) {
		t = (t - 1.f) / d;
		return t * t + t + t + 1.f;
	}
	return 0.f;
}
inline float saw(float ph, float d) { return 2.f * ph - 1.f - blep(ph, d); }
inline float square(float ph, float d, float pw) {
	float y = ph < pw ? 1.f : -1.f;
	y += blep(ph, d);
	float t = ph - pw;
	if (t < 0.f)
		t += 1.f;
	return y - blep(t, d);
}
inline float noteHz(float n) { return 440.f * std::exp2((n - 69.f) * (1.f / 12.f)); }

struct Rand {
	uint32_t s = 0x1234567u;
	float next() {
		s ^= s << 13, s ^= s >> 17, s ^= s << 5;
		return (float) (int32_t) s * 4.6566e-10f;
	}
};

struct Env { // attack, decay, sustain, release; once per block
	float v = 0.f;
	int stage = 0; // 0 off 1 attack 2 decay 3 release
	void on() { stage = 1; }
	void off() {
		if (stage)
			stage = 3;
	}
	float tick(float a, float d, float s, float r, float dt) {
		if (stage == 1) {
			v += dt / (a < 0.001f ? 0.001f : a);
			if (v >= 1.f)
				v = 1.f, stage = 2;
		} else if (stage == 2)
			v += (s - v) * (1.f - std::exp(-dt * 3.f / d));
		else if (stage == 3) {
			v *= std::exp(-dt * 4.f / r);
			if (v < 1e-3f)
				v = 0.f, stage = 0;
		}
		return v;
	}
};

struct Svf {
	float a = 0.f, b = 0.f, g = 0.1f, k = 1.f, h = 1.f;
	void set(float fc, float q, float sr) {
		float x = PI * clampf(fc, 20.f, 0.42f * sr) / sr;
		g = x * (1.f + x * x * (0.33333f + x * x * 0.13333f)); // tan
		if (fc > 0.25f * sr)
			g = std::tan(x);
		k = 1.f / q;
		h = 1.f / (1.f + g * (g + k));
	}
	float low(float x) {
		float hp = (x - (g + k) * a - b) * h;
		float bp = g * hp + a;
		a = g * hp + bp;
		float lp = g * bp + b;
		b = g * bp + lp;
		return lp;
	}
};

// ------------------------------------------------------------------------------------------------ the sounds
enum Sub { SUB_OFF, SUB_SINE, SUB_808, SUB_SQUARE };
enum Body { BODY_OFF, BODY_SAW, BODY_SQUARE, BODY_REESE, BODY_ACID };
enum Top { TOP_OFF, TOP_GROWL, TOP_HOOVER, TOP_WOBBLE };
struct BebenSound {
	const char* name;
	int sub, body, top;
	float subLvl, bodyLvl, topLvl;
	float shape;                // drop of the 808, detune of the body, index of the growl
	float cut, q, fenv, fdec;   // cutoff (Hz), resonance, envelope (octaves), its decay (s)
	float drive;
	float a, d, s, r, glide;    // amp envelope (s), glide (s)
	float gain;
};
static const BebenSound BEBENS[] = {
    {"808 LONG", SUB_808, BODY_OFF, TOP_OFF, 1.f, 0.f, 0.f, 0.5f, 4000, 0.7f, 0, 0.2f, 0.35f, 0.001f, 2.2f, 0.0f, 0.25f, 0.06f, 0.95f},
    {"808 SHORT", SUB_808, BODY_OFF, TOP_OFF, 1.f, 0.f, 0.f, 0.3f, 3000, 0.7f, 0, 0.2f, 0.55f, 0.001f, 0.7f, 0.0f, 0.1f, 0.05f, 0.9f},
    {"ROUND SUB", SUB_SINE, BODY_SQUARE, TOP_OFF, 0.9f, 0.18f, 0.f, 0.f, 500, 0.7f, 1.0f, 0.15f, 0.15f, 0.004f, 1.f, 0.85f, 0.1f, 0.04f, 0.9f},
    {"FAT SAW", SUB_SINE, BODY_SAW, TOP_OFF, 0.6f, 0.6f, 0.f, 0.15f, 280, 1.1f, 2.6f, 0.22f, 0.25f, 0.002f, 0.8f, 0.7f, 0.09f, 0.04f, 0.75f},
    {"FUNK SQUARE", SUB_OFF, BODY_SQUARE, TOP_OFF, 0.f, 0.9f, 0.f, 0.f, 380, 1.8f, 2.8f, 0.12f, 0.2f, 0.002f, 0.4f, 0.5f, 0.06f, 0.05f, 0.75f},
    {"REESE", SUB_SINE, BODY_REESE, TOP_OFF, 0.5f, 0.8f, 0.f, 0.6f, 700, 0.9f, 0.6f, 0.4f, 0.35f, 0.006f, 1.f, 1.f, 0.14f, 0.06f, 0.75f},
    {"ACID", SUB_OFF, BODY_ACID, TOP_OFF, 0.f, 1.f, 0.f, 0.f, 260, 7.f, 3.2f, 0.16f, 0.45f, 0.001f, 0.35f, 0.4f, 0.05f, 0.05f, 0.6f},
    {"GROWL", SUB_SINE, BODY_OFF, TOP_GROWL, 0.6f, 0.f, 0.6f, 0.6f, 1600, 1.2f, 1.2f, 0.3f, 0.4f, 0.003f, 1.f, 0.9f, 0.1f, 0.05f, 0.7f},
    {"WOBBLE", SUB_SINE, BODY_REESE, TOP_WOBBLE, 0.6f, 0.7f, 0.f, 0.4f, 300, 2.5f, 0.f, 0.3f, 0.4f, 0.004f, 1.f, 1.f, 0.1f, 0.05f, 0.7f},
    {"HOOVER", SUB_SINE, BODY_OFF, TOP_HOOVER, 0.4f, 0.f, 0.7f, 0.5f, 2400, 0.8f, 0.5f, 0.3f, 0.3f, 0.006f, 1.f, 1.f, 0.12f, 0.06f, 0.7f},
};
static const int NUM_BEBEN = sizeof BEBENS / sizeof *BEBENS;

enum Model { M_RHODES, M_ORGAN, M_BELL, M_MARIMBA, M_PLUCK, M_SQUARE, M_SAW, M_FLUTE };
struct FunkeSound {
	const char* name;
	int model;
	float timbre, bite;
	float cut, q, fenv, fdec;
	float a, d, s, r;
	float vib;  // semitones
	float gain;
};
static const FunkeSound FUNKES[] = {
    {"RHODES", M_RHODES, 0.45f, 0.5f, 5000, 0.7f, 0.f, 0.3f, 0.001f, 2.f, 0.6f, 0.25f, 0.f, 0.55f},
    {"DARK RHODES", M_RHODES, 0.2f, 0.2f, 1100, 0.8f, 0.8f, 0.4f, 0.002f, 2.f, 0.6f, 0.3f, 0.f, 0.7f},
    {"ORGAN", M_ORGAN, 0.5f, 0.4f, 5000, 0.7f, 0.f, 0.3f, 0.003f, 1.f, 1.f, 0.06f, 0.05f, 0.45f},
    {"BELL", M_BELL, 0.5f, 0.6f, 8000, 0.7f, 0.f, 0.3f, 0.001f, 2.f, 1.f, 0.8f, 0.f, 0.45f},
    {"MARIMBA", M_MARIMBA, 0.4f, 0.5f, 6000, 0.7f, 0.f, 0.3f, 0.001f, 1.f, 1.f, 0.2f, 0.f, 0.7f},
    {"PLUCK", M_PLUCK, 0.6f, 0.6f, 7000, 0.7f, 0.f, 0.3f, 0.001f, 1.f, 1.f, 0.2f, 0.f, 0.8f},
    {"CHIP SQUARE", M_SQUARE, 0.3f, 0.2f, 3500, 0.9f, 0.8f, 0.2f, 0.002f, 0.5f, 0.6f, 0.08f, 0.12f, 0.38f},
    {"SAW LEAD", M_SAW, 0.4f, 0.2f, 1800, 1.4f, 1.6f, 0.3f, 0.003f, 0.8f, 0.8f, 0.12f, 0.15f, 0.4f},
    {"FLUTE", M_FLUTE, 0.5f, 0.5f, 5000, 0.7f, 0.f, 0.3f, 0.04f, 1.f, 0.9f, 0.15f, 0.18f, 0.5f},
    {"SAW PAD", M_SAW, 0.6f, 0.f, 900, 0.8f, 0.9f, 1.2f, 0.25f, 1.5f, 0.85f, 0.7f, 0.06f, 0.42f},
    {"STRINGS", M_SAW, 0.8f, 0.f, 2600, 0.7f, 0.f, 1.f, 0.18f, 1.f, 1.f, 0.5f, 0.1f, 0.3f},
    {"SOFT ORGAN", M_ORGAN, 0.15f, 0.f, 1800, 0.7f, 0.f, 1.f, 0.06f, 1.f, 1.f, 0.4f, 0.05f, 0.5f},
    {"BREATH", M_FLUTE, 1.f, 0.2f, 2500, 0.7f, 0.f, 1.f, 0.2f, 1.f, 1.f, 0.6f, 0.1f, 0.5f},
    {"STAB", M_SAW, 0.5f, 0.6f, 1400, 1.6f, 2.f, 0.12f, 0.001f, 0.25f, 0.15f, 0.12f, 0.f, 0.5f},
};
static const int NUM_FUNKE = sizeof FUNKES / sizeof *FUNKES;

// ------------------------------------------------------------------------------------------------ BEBEN, slim (mono)
struct Beben {
	float sr = 44118.f, dt = BLOCK / 44118.f;
	int sound = 0;
	float tone = 0.f, decay = 1.f; // the page SOUND: octaves on the cutoff, times the decays
	float beatSec = 0.5f;
	float note = 36.f, target = 36.f, vel = 1.f, age = 0.f;
	bool acc = false;
	int held = -1;
	Env amp, flt;
	Svf f;
	float ph = 0.f, phm = 0.f, p3[4] = {0.f, 0.27f, 0.55f, 0.81f}, lfo = 0.f, lastAmp = 0.f, dc = 0.f;
	Rand rnd;
	void on(int n, float v, bool accent, bool slide) {
		target = (float) n;
		held = n;
		if (slide && amp.stage && amp.stage != 3) {
			acc = accent;
			return;
		}
		if (!slide || !amp.stage)
			note = target;
		vel = v, acc = accent, age = 0.f;
		if (amp.v < 0.02f)
			ph = 0.f;
		amp.on(), flt.v = 0.f, flt.on();
	}
	void off(int n) {
		if (n == held || n < 0)
			amp.off(), flt.off(), held = -1;
	}
	void render(float* out) {
		const BebenSound& S = BEBENS[sound];
		if (!amp.stage && lastAmp <= 0.f)
			return;
		age += dt;
		note += (target - note) * (1.f - std::exp(-dt / (S.glide * 0.5f + 0.001f)));
		float a = amp.tick(S.a, S.d * decay, S.s, S.r, dt) * (0.55f + 0.45f * vel) * (acc ? 1.25f : 1.f);
		float fe = flt.tick(0.001f, S.fdec * decay, 0.f, 0.1f, dt);
		float drop = S.sub == SUB_808 ? 14.f * std::exp(-age / (0.012f + 0.03f * S.shape)) : 0.f;
		float hz = noteHz(note), d = hz / sr, ds = noteHz(note + drop) / sr;
		lfo = wrap(lfo + dt / (beatSec * 0.5f));
		float wob = S.top == TOP_WOBBLE ? 3.f * (0.5f - 0.5f * sin1(lfo + 0.25f)) : 0.f;
		float fc = S.cut * std::exp2(tone + S.fenv * fe * (0.6f + 0.4f * vel) + (acc ? 0.6f : 0.f) + (note - 36.f) * 0.03f + wob);
		f.set(fc, S.q, sr);
		float dr = 1.f + 4.f * S.drive, mk = 1.f / sat(dr) * S.gain;
		float det = 0.002f + 0.012f * S.shape;
		static const float SP[4] = {-1.f, -0.35f, 0.3f, 1.f};
		float idx = S.top == TOP_GROWL ? 1.6f * S.shape * (0.4f + fe) : 0.f;
		float da = (a - lastAmp) * (1.f / BLOCK), g = lastAmp;
		for (int i = 0; i < BLOCK; i++) {
			g += da;
			ph = wrap(ph + ds);
			float sub = 0.f, x = 0.f;
			if (S.sub == SUB_SQUARE)
				sub = square(ph, ds, 0.5f) * 0.6f;
			else if (S.sub)
				sub = sin1(ph);
			if (S.body == BODY_SAW)
				p3[0] = wrap(p3[0] + d), p3[1] = wrap(p3[1] + d * (1.f + det)), x = 0.6f * (saw(p3[0], d) + saw(p3[1], d)) * S.bodyLvl;
			else if (S.body == BODY_SQUARE)
				p3[0] = wrap(p3[0] + d), x = square(p3[0], d, 0.45f) * S.bodyLvl;
			else if (S.body == BODY_ACID)
				p3[0] = wrap(p3[0] + d), x = saw(p3[0], d) * S.bodyLvl;
			else if (S.body == BODY_REESE) {
				for (int k = 0; k < 4; k++)
					p3[k] = wrap(p3[k] + d * (1.f + SP[k] * det)), x += saw(p3[k], d);
				x *= 0.4f * S.bodyLvl;
			}
			if (S.top == TOP_GROWL) {
				phm = wrap(phm + d * 1.5f);
				p3[0] = wrap(p3[0] + d);
				x += sat(1.8f * sin1(p3[0] + 4.f + idx * sin1(phm))) * S.topLvl;
			} else if (S.top == TOP_HOOVER) {
				for (int k = 0; k < 3; k++)
					p3[k] = wrap(p3[k] + d * (1.f + SP[k + (k > 0)] * det * 1.5f)), x += 0.4f * square(p3[k], d, 0.5f + 0.35f * sin1(lfo * 0.5f + 0.33f * k)) * S.topLvl;
			}
			float y = f.low(x) + sub * S.subLvl;
			y = sat(y * dr) * mk * g;
			dc += (y - dc) * 0.0008f;
			out[i] += y - dc;
		}
		lastAmp = amp.stage ? a : 0.f;
	}
};

// ------------------------------------------------------------------------------------------------ FUNKE, slim
struct FunkeVoice {
	static const int KS = 1024; // the plucked string: down to 43 Hz
	float ph[4] = {}, ex0 = 0.f, ex1 = 0.f, ex2 = 0.f, k0 = 1.f, k1 = 1.f, k2 = 1.f;
	float note = 60.f, target = 60.f, vel = 1.f, age = 0.f, last = 0.f, ksz = 0.f;
	int held = -1, ksw = 0, order = 0;
	Env amp, flt;
	Svf f;
	float ks[KS] = {};
	bool busy() const { return amp.stage != 0 || last > 0.f; }
};
template <int N>
struct Funke {
	float sr = 44118.f, dt = BLOCK / 44118.f;
	int sound = 0, count = 0;
	float tone = 0.f, decay = 1.f, lfo = 0.f;
	FunkeVoice v[N];
	Rand rnd;
	void on(int n, float vel, bool slide) {
		const FunkeSound& S = FUNKES[sound];
		if (slide)
			for (FunkeVoice& x : v)
				if (x.held >= 0) {
					x.held = n, x.target = (float) n;
					return;
				}
		int best = 0;
		float score = 1e9f;
		for (int i = 0; i < N; i++) {
			float s = !v[i].busy() ? -1.f : v[i].held < 0 ? v[i].last : 10.f + (float) (v[i].order & 0xffff);
			if (v[i].held == n)
				s = -2.f;
			if (s < score)
				score = s, best = i;
		}
		FunkeVoice& x = v[best];
		x.order = ++count;
		x.held = n, x.note = x.target = (float) n, x.vel = vel, x.age = 0.f;
		float hz = noteHz((float) n), low = std::sqrt(220.f / hz), bs = S.bite * (0.5f + 0.5f * vel);
		auto K = [&](float tau) { return std::exp(-dt / (tau * decay)); };
		x.ex0 = x.ex1 = 1.f, x.ex2 = bs;
		x.k0 = x.k1 = x.k2 = 1.f;
		if (S.model == M_RHODES)
			x.k0 = K(3.f * low), x.k1 = K(0.9f * low), x.k2 = K(0.02f);
		else if (S.model == M_BELL)
			x.k0 = K(2.6f * low), x.k1 = K(0.9f), x.k2 = K(0.04f);
		else if (S.model == M_MARIMBA)
			x.k0 = K(0.5f * low), x.k1 = K(0.11f * low), x.k2 = K(0.02f);
		else if (S.model == M_ORGAN)
			x.k2 = K(0.15f);
		else if (S.model == M_SQUARE || S.model == M_FLUTE)
			x.k2 = K(0.04f);
		if (S.model == M_PLUCK) {
			int len = (int) (sr / hz) + 2;
			len = len > FunkeVoice::KS - 2 ? FunkeVoice::KS - 2 : len;
			float z = 0.f, k = 0.15f + 0.8f * bs, mean = 0.f;
			for (int i = 0; i < len; i++)
				z += (rnd.next() - z) * k, x.ks[i] = z, mean += z;
			mean /= (float) len;
			for (int i = 0; i < len; i++)
				x.ks[i] -= mean;
			x.ksw = len, x.ksz = 0.f;
		}
		if (x.amp.v < 0.02f)
			for (float& p : x.ph)
				p = 0.f;
		if (S.model == M_SAW)
			x.ph[1] = 0.37f, x.ph[2] = 0.71f;
		x.amp.on(), x.flt.v = 0.f, x.flt.on();
	}
	void off(int n) {
		for (FunkeVoice& x : v)
			if (x.held >= 0 && (n < 0 || x.held == n))
				x.held = -1, x.amp.off(), x.flt.off();
	}
	void render(float* out) {
		const FunkeSound& S = FUNKES[sound];
		lfo = wrap(lfo + 5.2f * dt);
		for (FunkeVoice& x : v) {
			if (!x.busy())
				continue;
			x.age += dt;
			x.note += (x.target - x.note) * 0.25f;
			float vib = S.vib * clampf((x.age - 0.25f) * 4.f, 0.f, 1.f) * sin1(lfo);
			float hz = noteHz(x.note + vib), d = hz / sr;
			float a = x.amp.tick(S.a, S.d * decay, S.s, S.r * decay, dt) * (0.35f + 0.65f * x.vel) * S.gain;
			float fe = x.flt.tick(0.001f, S.fdec * decay, 0.f, 0.2f, dt);
			x.f.set(S.cut * std::exp2(tone + S.fenv * fe + (x.note - 60.f) * 0.04f), S.q, sr);
			float T = S.timbre, B = x.ex2;
			float da = (a - x.last) * (1.f / BLOCK), g = x.last, *p = x.ph;
			float e0 = x.ex0, e1 = x.ex1, d0 = e0 * (x.k0 - 1.f) / BLOCK, d1 = e1 * (x.k1 - 1.f) / BLOCK;
			float delay = 0.f, lpA = 0.f, fb = 0.f;
			if (S.model == M_PLUCK) {
				lpA = 0.6f - 0.45f * T;
				delay = clampf(sr / hz - lpA / (1.f - lpA), 2.f, FunkeVoice::KS - 3.f);
				fb = std::exp(-6.9f / (hz * (0.5f + 3.f * T) * decay));
			}
			float cents = 1.f + 0.010f * T * T, sq = 0.5f - 0.35f * T;
			for (int i = 0; i < BLOCK; i++) {
				g += da, e0 += d0, e1 += d1;
				float y = 0.f;
				switch (S.model) {
					case M_RHODES: {
						p[0] = wrap(p[0] + d), p[2] = wrap(p[2] + d * 7.03f);
						float c = sin1(p[0] + 4.f + 0.16f * ((0.15f + 1.6f * T) * e1 + 2.2f * B) * sin1(p[0])) + 0.2f * B * sin1(p[2]);
						y = (c + 0.35f * T * c * c - 0.17f * T) * e0;
						break;
					}
					case M_ORGAN:
						p[0] = wrap(p[0] + d * 0.5f), p[1] = wrap(p[1] + d * 1.5f);
						y = 0.7f * sin1(p[0] * 2.f) + (0.3f + 0.4f * T) * sin1(p[0]) + T * 0.5f * sin1(p[1]) + (T * 0.5f + B) * sin1(p[0] * 4.f) + T * T * 0.4f * sin1(p[0] * 8.f);
						break;
					case M_BELL:
						p[0] = wrap(p[0] + d), p[1] = wrap(p[1] + d * (1.41f + 3.78f * T)), p[2] = wrap(p[2] + d * 2.76f);
						y = (sin1(p[0] + 4.f + 0.16f * ((0.6f + 2.f * e1) * 0.8f + 2.f * B) * sin1(p[1])) + 0.3f * e1 * sin1(p[2])) * e0;
						break;
					case M_MARIMBA:
						p[0] = wrap(p[0] + d), p[1] = wrap(p[1] + d * 3.99f);
						y = sin1(p[0]) * e0 + (0.15f + 0.6f * T) * e1 * sin1(p[1]) + 0.4f * B * rnd.next() * e1;
						break;
					case M_PLUCK: {
						float rp = (float) x.ksw - delay;
						if (rp < 0.f)
							rp += FunkeVoice::KS;
						int i0 = (int) rp;
						float fr = rp - (float) i0, s0 = x.ks[i0 & (FunkeVoice::KS - 1)], s1 = x.ks[(i0 + 1) & (FunkeVoice::KS - 1)];
						x.ksz += (s0 + (s1 - s0) * fr - x.ksz) * (1.f - lpA);
						x.ks[x.ksw] = x.ksz * fb;
						x.ksw = (x.ksw + 1) & (FunkeVoice::KS - 1);
						y = 2.2f * x.ksz;
						break;
					}
					case M_SQUARE: {
						float ds = d * (1.f + B);
						p[0] = wrap(p[0] + ds);
						y = square(p[0], ds, sq);
						break;
					}
					case M_SAW:
						p[0] = wrap(p[0] + d), p[1] = wrap(p[1] + d * cents), p[2] = wrap(p[2] + d * (2.f - cents));
						y = 0.5f * (saw(p[0], d) + saw(p[1], d) + saw(p[2], d));
						if (S.bite > 0.f)
							p[3] = wrap(p[3] + 2.f * d), y = sat((y + 0.5f * S.bite * saw(p[3], 2.f * d)) * (1.f + S.bite));
						break;
					default:
						p[0] = wrap(p[0] + d);
						y = sin1(p[0]) + T * (0.22f * sin1(2.f * p[0]) + 0.08f * sin1(3.f * p[0])) + (0.03f * T + 0.5f * B) * rnd.next();
						break;
				}
				out[i] += x.f.low(y) * g;
			}
			x.ex0 *= x.k0, x.ex1 *= x.k1, x.ex2 *= x.k2;
			x.last = x.amp.stage ? a : 0.f;
			if (x.ex0 < 1e-3f)
				x.amp.stage = 0, x.last = 0.f;
		}
	}
};

// ------------------------------------------------------------------------------------------------ effects: one bus
struct Fx {
	// 16 bit lines: 1.49 s of echo at half rate and a small reverb, 90 KB together (the FM-1's pool has 336 KB)
	static const int E = 32768;
	int16_t echo[E];
	int16_t rv[4][2048];
	int ew = 0, rw = 0;
	float eT = 0.f, elp = 0.f, half = 0.f, eOut = 0.f, ePrev = 0.f, rz[4] = {}, hp = 0.f;
	float ls[2] = {}, sr = 44118.f, env = 0.f;
	Svf dj[2];
	bool tick = false;
	void clear() { memset(echo, 0, sizeof echo), memset(rv, 0, sizeof rv); }
	static int16_t pack(float x) { return (int16_t) (clampf(x, -1.f, 1.f) * 32767.f); }
	/** dry: the mix; send: what goes to echo and reverb; filter -1..1 (low pass .. high pass) */
	void process(const float* dry, const float* send, float* L, float* R, float echoAmt, float revAmt, float drive, float filter, float echoSec, float vol) {
		static const int LEN[4] = {1423, 1637, 1873, 2039};
		float want = clampf(echoSec * sr * 0.5f, 64.f, (float) E - 2.f);
		eT = eT <= 0.f ? want : eT + (want - eT) * 0.02f;
		float fc = filter < 0.f ? 18000.f * std::exp2(filter * 7.5f) : 20.f * std::exp2(filter * 7.5f);
		bool fOn = std::fabs(filter) > 0.02f;
		if (fOn)
			dj[0].set(fc, 1.1f, sr), dj[1].set(fc, 1.1f, sr);
		float dg = 1.f + 5.f * drive * drive, dm = 1.f / (1.f + 1.6f * drive);
		for (int i = 0; i < BLOCK; i++) {
			// echo at half the rate (darker, as a tape)
			half += 0.5f * send[i];
			if ((tick = !tick)) {
				float rp = (float) ew - eT;
				if (rp < 0.f)
					rp += E;
				int i0 = (int) rp;
				float fr = rp - (float) i0;
				float a = echo[i0 & (E - 1)] * (1.f / 32768.f), b = echo[(i0 + 1) & (E - 1)] * (1.f / 32768.f);
				ePrev = eOut, eOut = a + (b - a) * fr;
				elp += (half + 0.48f * eOut - elp) * 0.6f;
				hp += (elp - hp) * 0.03f;
				echo[ew] = pack(elp - hp);
				ew = (ew + 1) & (E - 1);
				half = 0.f;
			}
			float e = (tick ? 0.5f * (ePrev + eOut) : eOut) * echoAmt;
			// reverb: four lines through a Hadamard matrix
			float in = 0.35f * (send[i] + e), o[4];
			for (int k = 0; k < 4; k++) {
				float x = rv[k][(rw - LEN[k]) & 2047] * (1.f / 32768.f);
				rz[k] += (x - rz[k]) * 0.45f;
				o[k] = rz[k];
			}
			float s0 = o[0] + o[1], s1 = o[0] - o[1], s2 = o[2] + o[3], s3 = o[2] - o[3];
			rv[0][rw] = pack(in + 0.42f * (s0 + s2)), rv[1][rw] = pack(in + 0.42f * (s1 + s3));
			rv[2][rw] = pack(0.42f * (s0 - s2) - in), rv[3][rw] = pack(0.42f * (s1 - s3));
			rw = (rw + 1) & 2047;
			float l = dry[i] + e + revAmt * 1.6f * (o[0] - o[2]), r = dry[i] + e + revAmt * 1.6f * (o[1] - o[3]);
			if (drive > 0.01f)
				l = sat(l * dg) * dm, r = sat(r * dg) * dm;
			if (fOn) {
				float a = dj[0].low(l), b = dj[1].low(r);
				l = filter < 0.f ? a : l - a, r = filter < 0.f ? b : r - b;
			}
			// a soft limiter, so nothing clips
			float pk = std::fabs(l) > std::fabs(r) ? std::fabs(l) : std::fabs(r);
			env = pk > env ? pk : env * 0.9997f;
			float g = (env > 0.8f ? 0.8f / env : 1.f) * vol;
			L[i] = l * g, R[i] = r * g;
		}
	}
};
} // namespace gfm
