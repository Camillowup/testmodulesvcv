// SPDX-License-Identifier: GPL-3.0-only
// BEBEN – the effects: four slots in a row; each slot takes one of six effects (DRIVE, CRUSH, MOD, EQ, SPACE,
// DYNAMICS), each with its types and four knobs. The order of the slots is the order of the chain. Stereo.
// The reverb is SCHMELZ's. Plain C++ without Rack.
#pragma once
#include "../../genra/schmelz/SchmelzDsp.hpp"
#include "../../genra/mono/MonoDsp.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace beben {

enum Effect { E_DRIVE, E_CRUSH, E_MOD, E_EQ, E_SPACE, E_DYN, NUM_EFFECTS };
static const char* const EFFECT_NAMES[NUM_EFFECTS] = {"DRIVE", "CRUSH", "MOD", "EQ", "SPACE", "DYNAMICS"};
static const int MAX_TYPES = 5;
static const int TYPE_COUNT[NUM_EFFECTS] = {5, 3, 3, 2, 4, 2};
static const char* const TYPE_NAMES[NUM_EFFECTS][MAX_TYPES] = {
    {"TUBE", "TAPE", "FUZZ", "FOLD", "RECTIFY"},
    {"BITCRUSH", "DOWNSAMPLE", "BOTH", "", ""},
    {"CHORUS", "PHASER", "FLANGER", "", ""},
    {"3 BAND", "TILT", "", "", ""},
    {"ROOM", "PLATE", "DELAY", "PING PONG", ""},
    {"OTT", "COMP", "", "", ""}};
static const char* const KNOB_NAMES[NUM_EFFECTS][4] = {
    {"DRIVE", "TONE", "BIAS", "MIX"},     {"BITS", "RATE", "JITTER", "MIX"}, {"RATE", "DEPTH", "FDBK", "MIX"},
    {"LOW", "MID", "FREQ", "HIGH"},       {"TIME", "FDBK", "DAMP", "MIX"},   {"AMOUNT", "SPEED", "SUB MONO", "WIDTH"}};
// the knobs a slot gets when its effect is chosen
static const float KNOB_DEFAULTS[NUM_EFFECTS][4] = {
    {0.4f, 0.6f, 0.2f, 1.f}, {0.4f, 0.3f, 0.f, 1.f}, {0.3f, 0.5f, 0.2f, 0.5f},
    {0.5f, 0.5f, 0.5f, 0.5f}, {0.4f, 0.3f, 0.5f, 0.25f}, {0.4f, 0.5f, 0.4f, 0.5f}};

using gmono::Biquad;
inline float fxsat(float x) { return gmono::sat(x); }

/** A stereo delay line. */
struct DLine {
	std::vector<float> b;
	int w = 0;
	void resize(int n) {
		b.assign(std::max(n, 4), 0.f);
		w = 0;
	}
	void push(float x) {
		b[w] = x;
		w = (w + 1) % (int) b.size();
	}
	float read(float d) const {
		int n = (int) b.size();
		d = std::min(std::max(d, 1.f), (float) (n - 2));
		float p = (float) w - d;
		while (p < 0.f)
			p += n;
		int i = (int) p;
		float f = p - i;
		return b[i % n] + (b[(i + 1) % n] - b[i % n]) * f;
	}
};

struct Slot {
	float fs = 48000.f;
	int effect = E_DRIVE, type = 0;
	float k[4] = {0.4f, 0.6f, 0.2f, 1.f};
	float amount = 1.f; // the FX macro (0..1): how much of the slot's wet sound
	bool on = true;
	// DRIVE
	float dLp[2] = {}, dHp[2] = {};
	// CRUSH
	float cHold[2] = {}, cCnt = 0.f;
	uint32_t rng = 0x9e3779b9u;
	// MOD
	DLine mL, mR;
	float mPh = 0.f, apZ[2][6] = {}, mFb[2] = {};
	// EQ
	Biquad eqLo[2], eqMid[2], eqHi[2];
	float eqK[4] = {-1.f, -1.f, -1.f, -1.f};
	int eqType = -1;
	float tilt[2] = {};
	// SPACE
	gschmelz::Reverb verb;
	DLine dL, dR;
	float dDamp[2] = {};
	// DYNAMICS
	float bandLp1[2] = {}, bandLp2[2] = {}, bandHp[2] = {}, env3[3] = {}, monoLp[2] = {}, cEnv = 0.f;

	void setSampleRate(float sr) {
		fs = sr;
		mL.resize((int) (0.05f * sr) + 8), mR.resize((int) (0.05f * sr) + 8);
		dL.resize((int) (1.6f * sr) + 8), dR.resize((int) (1.6f * sr) + 8);
		verb.setSampleRate(sr);
		for (float& x : eqK)
			x = -1.f;
	}
	float rnd() {
		rng ^= rng << 13, rng ^= rng >> 17, rng ^= rng << 5;
		return (rng >> 8) * (1.f / 16777216.f);
	}
	static float onePoleK(float fc, float fs) { return 1.f - std::exp(-2.f * 3.14159265f * fc / fs); }

	void process(float& l, float& r) {
		if (!on || amount <= 0.0001f)
			return;
		float in[2] = {l, r}, out[2] = {l, r};
		float dt = 1.f / fs;
		switch (effect) {
			case E_DRIVE: {
				float g = 1.f + 30.f * k[0] * k[0];
				float bias = (k[2] - 0.5f) * 0.8f;
				float lpk = onePoleK(400.f * std::pow(45.f, k[1]), fs);
				for (int c = 0; c < 2; c++) {
					float x = in[c] * g + bias * (type == 0 ? 1.f : 0.3f);
					float y;
					switch (type) {
						default:
						case 0: y = fxsat(x) - fxsat(bias); break;                              // TUBE: asymmetric
						case 1: y = std::tanh(0.7f * x) * 1.1f; break;                           // TAPE: soft
						case 2: y = std::max(-0.7f, std::min(0.7f, x)) * 1.3f; break;            // FUZZ: hard
						case 3: y = std::sin(0.5f * 3.14159265f * x) ; break;                    // FOLD
						case 4: y = fxsat(std::fabs(x) * 1.2f - 0.4f + 0.6f * fxsat(x)); break; // RECTIFY: octave up grit
					}
					dLp[c] += (y - dLp[c]) * lpk; // TONE
					y = dLp[c] / std::max(1.f, 0.35f * std::sqrt(g));
					dHp[c] += (y - dHp[c]) * onePoleK(15.f, fs); // DC away
					out[c] = y - dHp[c];
				}
				mixInto(in, out, k[3]);
				break;
			}
			case E_CRUSH: {
				float bits = 16.f - 14.f * k[0];
				float q = std::pow(2.f, bits - 1.f);
				float hold = 1.f + 40.f * k[1] * k[1];
				bool doBits = type != 1, doRate = type != 0;
				cCnt -= 1.f;
				bool take = cCnt <= 0.f;
				if (take)
					cCnt += doRate ? hold * (1.f + k[2] * (rnd() - 0.5f) * 1.6f) : 1.f;
				for (int c = 0; c < 2; c++) {
					if (take || !doRate)
						cHold[c] = in[c];
					float y = cHold[c];
					if (doBits)
						y = std::round(y * q) / q;
					out[c] = y;
				}
				mixInto(in, out, k[3]);
				break;
			}
			case E_MOD: {
				float rate = 0.05f * std::pow(160.f, k[0]);
				mPh += rate * dt;
				mPh -= std::floor(mPh);
				for (int c = 0; c < 2; c++) {
					float lfo = std::sin(2.f * 3.14159265f * (mPh + (c ? 0.25f : 0.f)));
					if (type == 1) { // PHASER: six all-passes swept
						float fc = 200.f * std::pow(2.f, 3.5f + 2.5f * k[1] * lfo);
						float t = std::tan(3.14159265f * std::min(fc, 0.45f * fs) / fs);
						float a = (t - 1.f) / (t + 1.f);
						float x = in[c] + mFb[c] * 0.7f * k[2];
						for (int i = 0; i < 6; i++) {
							float y = a * x + apZ[c][i];
							apZ[c][i] = x - a * y;
							x = y;
						}
						mFb[c] = x;
						out[c] = x;
					} else { // CHORUS (15 ms) / FLANGER (2 ms) with feedback
						bool fl = type == 2;
						float base = fl ? 0.002f : 0.015f, depth = fl ? 0.0018f : 0.008f;
						float d = (base + depth * k[1] * (0.5f + 0.5f * lfo)) * fs;
						DLine& L = c ? mR : mL;
						float y = L.read(d);
						L.push(in[c] + y * (fl ? 0.9f : 0.5f) * k[2] * (c ? -1.f : 1.f) * (fl ? 1.f : 0.6f));
						out[c] = y;
					}
				}
				mixInto(in, out, k[3]);
				break;
			}
			case E_EQ: {
				if (type != eqType || k[0] != eqK[0] || k[1] != eqK[1] || k[2] != eqK[2] || k[3] != eqK[3]) {
					eqType = type;
					for (int i = 0; i < 4; i++)
						eqK[i] = k[i];
					for (int c = 0; c < 2; c++) {
						shelf(eqLo[c], 110.f, (k[0] - 0.5f) * 24.f, false);
						peak(eqMid[c], 120.f * std::pow(50.f, k[2]), 0.9f, (k[1] - 0.5f) * 24.f);
						shelf(eqHi[c], 5000.f, (k[3] - 0.5f) * 24.f, true);
					}
				}
				for (int c = 0; c < 2; c++) {
					if (type == 0)
						out[c] = eqHi[c].process(eqMid[c].process(eqLo[c].process(in[c])));
					else { // TILT: LOW tilts dark ↔ bright around FREQ, HIGH: air, MID: the level
						tilt[c] += (in[c] - tilt[c]) * onePoleK(120.f * std::pow(50.f, k[2]), fs);
						float t = (k[0] - 0.5f) * 2.f;
						out[c] = (tilt[c] * (1.f - t) + (in[c] - tilt[c]) * (1.f + t)) * (0.5f + k[1]);
						out[c] = eqHi[c].process(out[c]);
					}
				}
				mixInto(in, out, 1.f); // (the amount blends the EQ in)
				break;
			}
			case E_SPACE: {
				if (type <= 1) { // ROOM / PLATE: SCHMELZ's reverb
					float size = type == 0 ? 0.15f + 0.45f * k[0] : 0.45f + 0.55f * k[0];
					float wl, wr;
					verb.process(in[0], in[1], size, wl, wr);
					float dk = onePoleK(1500.f * std::pow(8.f, 1.f - k[2]), fs);
					dDamp[0] += (wl - dDamp[0]) * dk, dDamp[1] += (wr - dDamp[1]) * dk;
					out[0] = dDamp[0] * (0.7f + 0.6f * k[1]), out[1] = dDamp[1] * (0.7f + 0.6f * k[1]);
				} else { // DELAY / PING PONG (up to 1.5 s)
					float d = (0.02f + 1.48f * k[0] * k[0]) * fs;
					float yl = dL.read(d), yr = dR.read(d);
					float dk = onePoleK(1500.f * std::pow(8.f, 1.f - k[2]), fs);
					dDamp[0] += (yl - dDamp[0]) * dk, dDamp[1] += (yr - dDamp[1]) * dk;
					float fb = 0.9f * k[1];
					if (type == 2) {
						dL.push(in[0] + dDamp[0] * fb), dR.push(in[1] + dDamp[1] * fb);
					} else {
						dL.push(0.5f * (in[0] + in[1]) + dDamp[1] * fb), dR.push(dDamp[0] * fb);
					}
					out[0] = yl, out[1] = yr;
				}
				// a send: the dry stays, the wet is added
				for (int c = 0; c < 2; c++)
					out[c] = in[c] + out[c] * k[3] * 1.2f;
				mixInto(in, out, 1.f);
				break;
			}
			case E_DYN: {
				// OTT: three bands, each pushed up when quiet and down when loud; COMP: one band. SUB MONO: below the
				// crossover the side is taken out; WIDTH: the side louder or quieter.
				float att = onePoleK(1.f / (0.002f + 0.03f * (1.f - k[1])), fs), rel = onePoleK(1.f / (0.04f + 0.4f * (1.f - k[1])), fs);
				float amt = k[0];
				if (type == 0) {
					float k1 = onePoleK(120.f, fs), k2 = onePoleK(2500.f, fs);
					float lo[2], mi[2], hi[2];
					for (int c = 0; c < 2; c++) {
						bandLp1[c] += (in[c] - bandLp1[c]) * k1;
						bandLp2[c] += (in[c] - bandLp2[c]) * k2;
						lo[c] = bandLp1[c], mi[c] = bandLp2[c] - bandLp1[c], hi[c] = in[c] - bandLp2[c];
					}
					float* bands[3] = {lo, mi, hi};
					for (int bnd = 0; bnd < 3; bnd++) {
						float lv = std::max(std::fabs(bands[bnd][0]), std::fabs(bands[bnd][1]));
						env3[bnd] += (lv - env3[bnd]) * (lv > env3[bnd] ? att : rel);
						float target = 0.25f;
						float g = std::pow(target / std::max(env3[bnd], 0.003f), amt * 0.8f);
						g = std::min(std::max(g, 0.2f), 6.f);
						bands[bnd][0] *= g, bands[bnd][1] *= g;
					}
					for (int c = 0; c < 2; c++)
						out[c] = lo[c] + mi[c] + hi[c];
				} else {
					float lv = std::max(std::fabs(in[0]), std::fabs(in[1]));
					cEnv += (lv - cEnv) * (lv > cEnv ? att : rel);
					float th = 0.6f - 0.5f * amt;
					float g = cEnv > th ? std::pow(th / cEnv, 0.75f) : 1.f;
					float make = 1.f + 1.2f * amt;
					out[0] = in[0] * g * make, out[1] = in[1] * g * make;
				}
				// SUB MONO and WIDTH on the mid/side
				float mid = 0.5f * (out[0] + out[1]), side = 0.5f * (out[0] - out[1]);
				float mk = onePoleK(30.f + 300.f * k[2], fs);
				monoLp[0] += (side - monoLp[0]) * mk;
				side -= monoLp[0] * (k[2] > 0.01f ? 1.f : 0.f);
				side *= 2.f * k[3];
				out[0] = mid + side, out[1] = mid - side;
				mixInto(in, out, 1.f);
				break;
			}
			default: break;
		}
		l = out[0], r = out[1];
	}

	/** out = in + (wet - in) * mix * amount, written into out. */
	void mixInto(const float* in, float* out, float mix) {
		float m = std::min(1.f, std::max(0.f, mix)) * amount;
		for (int c = 0; c < 2; c++)
			out[c] = in[c] + (out[c] - in[c]) * m;
	}
	void shelf(Biquad& b, float fc, float db, bool high) {
		float A = std::pow(10.f, db / 40.f), w = 2.f * 3.14159265f * fc / fs, cs = std::cos(w), sn = std::sin(w);
		float al = sn / 2.f * std::sqrt(2.f), sq = 2.f * std::sqrt(A) * al;
		float b0, b1, b2, a0, a1, a2;
		if (!high) {
			b0 = A * ((A + 1) - (A - 1) * cs + sq), b1 = 2 * A * ((A - 1) - (A + 1) * cs), b2 = A * ((A + 1) - (A - 1) * cs - sq);
			a0 = (A + 1) + (A - 1) * cs + sq, a1 = -2 * ((A - 1) + (A + 1) * cs), a2 = (A + 1) + (A - 1) * cs - sq;
		} else {
			b0 = A * ((A + 1) + (A - 1) * cs + sq), b1 = -2 * A * ((A - 1) + (A + 1) * cs), b2 = A * ((A + 1) + (A - 1) * cs - sq);
			a0 = (A + 1) - (A - 1) * cs + sq, a1 = 2 * ((A - 1) - (A + 1) * cs), a2 = (A + 1) - (A - 1) * cs - sq;
		}
		b.b0 = b0 / a0, b.b1 = b1 / a0, b.b2 = b2 / a0, b.a1 = a1 / a0, b.a2 = a2 / a0;
	}
	void peak(Biquad& b, float fc, float q, float db) {
		float A = std::pow(10.f, db / 40.f), w = 2.f * 3.14159265f * std::min(fc, 0.45f * fs) / fs, al = std::sin(w) / (2.f * q);
		float a0 = 1 + al / A;
		b.b0 = (1 + al * A) / a0, b.b1 = -2 * std::cos(w) / a0, b.b2 = (1 - al * A) / a0, b.a1 = -2 * std::cos(w) / a0,
		b.a2 = (1 - al / A) / a0;
	}
};

/** The chain: four slots in a row, then DRY / WET against the input. */
struct Chain {
	Slot slot[4];
	void setSampleRate(float sr) {
		for (Slot& s : slot)
			s.setSampleRate(sr);
	}
	void process(float& l, float& r, float wet) {
		float dl = l, dr = r;
		for (Slot& s : slot)
			s.process(l, r);
		l = dl + (l - dl) * wet;
		r = dr + (r - dr) * wet;
		if (!std::isfinite(l) || !std::isfinite(r))
			l = r = 0.f;
		// safety: a soft ceiling for wild settings (transparent below ±1)
		if (std::fabs(l) > 1.f)
			l = (l > 0.f ? 1.f : -1.f) * (1.f + std::tanh(std::fabs(l) - 1.f));
		if (std::fabs(r) > 1.f)
			r = (r > 0.f ? 1.f : -1.f) * (1.f + std::tanh(std::fabs(r) - 1.f));
	}
};

} // namespace beben
