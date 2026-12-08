// SPDX-License-Identifier: GPL-3.0-only
// BEBEN – the bass synth (8 Dec 2026): three layers per voice (SUB, BODY, TOP), a filter with its own envelope, an amp
// envelope with glide, an LFO with three targets; 4 voices (POLY) or one (MONO, LEGATO). The FX are in BebenFx.hpp.
// Taken over from the family: the filter models and envelopes of GENRA MONO (gmono), the string and electric basses
// of GRUND (ggrund::Voice: UPRIGHT, E-BASS, PICK, SLAP). Plain C++ without Rack: test/beben_test.cpp runs it.
#pragma once
#include "../../genra/mono/MonoDsp.hpp"
#include "../../genra/grund/GrundDsp.hpp"
#include "BebenWt.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>

namespace beben {

using gmono::clampf;
using gmono::sat;
static const float PI = 3.14159265358979f;
static const float C4 = 261.6256f;
static const int NVOICES = 4;

// ------------------------------------------------------------------------------------------------ the models
enum SubModel { S_SINE, S_808, S_TRI, S_SQUARE, S_CLEANFM, NUM_SUB };
static const char* const SUB_NAMES[NUM_SUB] = {"SINE", "808", "TRIANGLE", "SQUARE SUB", "CLEAN FM"};
static const char* const SUB_HELP[NUM_SUB] = {
    "SHAPE: pure sine, then saturated, then folded",
    "SHAPE: how long the pitch drop takes. PITCH ENV: how far it drops",
    "SHAPE: triangle to a softer, skewed ramp",
    "SHAPE: pulse width (a rounded square, an octave of weight)",
    "SHAPE: a second, quiet sine modulates: clean overtones that cut through small speakers"};
enum BodyModel { B_ANALOG, B_REESE, B_ACID, B_UPRIGHT, B_EBASS, B_PICK, B_SLAP, NUM_BODY };
static const char* const BODY_NAMES[NUM_BODY] = {"ANALOG", "REESE", "ACID", "UPRIGHT", "E-BASS", "PICK", "SLAP"};
static const char* const BODY_HELP[NUM_BODY] = {
    "CHARACTER: triangle › saw › square › pulse (as GENRA MONO). DETUNE: a second oscillator, detuned",
    "CHARACTER: saws › hollow squares, and how much they drift. DETUNE: spread of the four saws",
    "CHARACTER: saw › square. DETUNE: the 303 filter's cutoff (the FILTER envelope opens it)",
    "CHARACTER: where the string is plucked. DETUNE: finger attack (GRUND's double bass)",
    "CHARACTER: pickup neck › bridge. DETUNE: finger attack (GRUND's electric bass)",
    "CHARACTER: pick position. DETUNE: pick hardness (GRUND)",
    "CHARACTER: brightness of the strings. DETUNE: thumb thump; ACC: pop (GRUND)"};
enum TopModel { T_FMGROWL, T_WAVETABLE, T_WOBBLE, T_FORMANT, T_NOISE, T_HOOVER, NUM_TOP };
static const char* const TOP_NAMES[NUM_TOP] = {"FM GROWL", "WAVETABLE", "WOBBLE", "FORMANT", "NOISE", "HOOVER"};
static const char* const TOP_HELP[NUM_TOP] = {
    "GROWL: FM index. MOTION: the modulator's ratio (growling, inharmonic in between)",
    "GROWL: position in the table. MOTION: which table (built-in, then your folder)",
    "GROWL: how deep it wobbles. MOTION: wobble rate (in time with the clock: 1/2 to 1/32)",
    "GROWL: the vowel (O · A · E · I). MOTION: how fast the vowel moves by itself",
    "GROWL: noise colour around the note. MOTION: resonance (from hiss to a whistle on the note)",
    "GROWL: detune and pulse movement of the three saws. MOTION: the pitch dip at the start"};

// the filter types: GENRA MONO's
using gmono::NUM_FILTERS;

// ------------------------------------------------------------------------------------------------ the knobs (0..1)
struct Params {
	// SUB
	int subModel = S_SINE;
	float subLevel = 0.8f, subTone = 1.f, subShape = 0.f, subDrive = 0.f, subPenv = 0.f;
	int subOct = 0;
	// BODY
	int bodyModel = B_ANALOG;
	float bodyLevel = 0.7f, bodyTone = 1.f, bodyDetune = 0.f, bodyChar = 0.33f, bodyFsend = 1.f;
	int bodyOct = 0;
	// TOP
	int topModel = T_FMGROWL;
	float topLevel = 0.f, topTone = 1.f, topGrowl = 0.3f, topMotion = 0.3f, topFsend = 1.f;
	int topOct = 0;
	// filter
	int ftype = gmono::LADDER24;
	float cutoff = 0.6f, res = 0.1f, fenv = 0.3f /* -1..1 */, fdrive = 0.f, key = 0.3f;
	// envelopes (times: 1 ms · 10000^x)
	float aA = 0.f, aD = 0.45f, aS = 1.f, aR = 0.3f, glide = 0.f;
	float fA = 0.f, fD = 0.4f, fS = 0.f, fR = 0.3f, fVel = 0.3f;
	float accent = 0.5f;
};

/** What the LFO and the CV add, per sample (in knob units unless said). */
struct Mod {
	float cutoff = 0.f;   // octaves
	float res = 0.f;
	float pitch = 0.f;    // semitones
	float subLevel = 0.f, bodyLevel = 0.f, topLevel = 0.f;
	float subTone = 0.f, bodyTone = 0.f, topTone = 0.f;
	float subShape = 0.f, bodyDetune = 0.f, bodyChar = 0.f, topGrowl = 0.f, topMotion = 0.f;
	float beatSec = 0.5f; // one beat (for WOBBLE in time)
};

inline float knobTime(float k) { return gmono::knobTime(k); }
inline float wrap(float p) { return p - std::floor(p); }
inline float blep(float t, float dt) { return gmono::polyblep(t, dt); }
inline float sawBl(float ph, float dt) { return 2.f * ph - 1.f - blep(ph, dt); }
inline float sqBl(float ph, float dt, float pw) {
	float y = ph < pw ? 1.f : -1.f;
	y += blep(ph, dt);
	float t2 = ph - pw;
	if (t2 < 0.f)
		t2 += 1.f;
	return y - blep(t2, dt);
}

/** A one-pole low-pass on a layer (TONE: 30 Hz · 667^x, fully open at 1). */
struct Tone {
	float z = 0.f, k = -1.f, a = 1.f, fs = -1.f;
	float process(float x, float tone, float sr) {
		tone = clampf(tone, 0.f, 1.f);
		if (tone >= 0.999f)
			return z = x;
		if (tone != k || sr != fs) {
			k = tone, fs = sr;
			float fc = 30.f * std::pow(667.f, tone);
			a = 1.f - std::exp(-2.f * PI * fc / sr);
		}
		return z += (x - z) * a;
	}
};

/** A resonant band-pass (state variable) for formants, wobble and pitched noise. */
struct Svf {
	float z1 = 0.f, z2 = 0.f;
	void reset() { z1 = z2 = 0.f; }
	/** returns low; band and high through the references */
	float process(float x, float fc, float q, float sr, float& bp, float& hp) {
		float g = std::tan(PI * clampf(fc, 10.f, 0.45f * sr) / sr);
		float R = 1.f / (2.f * std::max(q, 0.3f));
		float h = (x - (2.f * R + g) * z1 - z2) / (1.f + 2.f * R * g + g * g);
		bp = g * h + z1;
		z1 = g * h + bp;
		float lp = g * bp + z2;
		z2 = g * bp + lp;
		hp = h;
		return lp;
	}
};

// ------------------------------------------------------------------------------------------------ one voice
struct Voice {
	float fs = 48000.f;
	bool gate = false, active = false, started = false;
	float pitch = -2.f, target = -2.f; // V/OCT
	float vel = 0.8f;
	bool acc = false;
	float age = 0.f;
	// SUB
	float sPh = 0.f, sPhM = 0.f, sDrop = 0.f, sSqLp1 = 0.f, sSqLp2 = 0.f;
	Tone sTone;
	// BODY
	gmono::Osc o1, o2;
	float rPh[4] = {0.f, 0.27f, 0.55f, 0.81f}, rDrift[4] = {};
	gmono::Filter acidF;
	ggrund::Voice str; // GRUND's strings and electric basses
	ggrund::Params strP;
	ggrund::Input strIn;
	Tone bTone;
	// TOP
	float tPh = 0.f, tPhM = 0.f, tPh3[3] = {0.f, 0.33f, 0.66f}, tLfo = 0.f, tVow = 0.f, tDip = 0.f;
	Svf fA, fB, fC;
	Tone tTone;
	uint32_t rng = 0x12345u;
	// filter, envelopes
	gmono::Filter filt;
	gmono::Env aenv, fenv;
	float lastEnv = 0.f;
	// declick on a restrike
	float jump = 0.f, prev = 0.f, declickK = 0.99f;
	// the last layer outputs (for the scope)
	float outSub = 0.f, outBody = 0.f, outTop = 0.f;
	// the wavetable this voice reads (set by the module)
	const Table* table = nullptr;

	Voice() { setSampleRate(48000.f); }
	void setSampleRate(float sr) {
		fs = sr;
		str.setSampleRate(sr);
		declickK = std::exp(-1.f / (0.003f * sr));
	}
	float noise() {
		rng ^= rng << 13, rng ^= rng >> 17, rng ^= rng << 5;
		return (int32_t) rng * 4.6566e-10f;
	}

	/** A new note (or a tie, legato: pitch glides, nothing restarts). */
	void noteOn(float voct, float v, bool a, bool tie, bool glide, const Params& p) {
		target = voct;
		if (!started || !glide)
			pitch = voct;
		started = true;
		gate = true;
		if (tie && active)
			return;
		if (active)
			jump = prev; // declick: the old sound's last value fades out
		vel = v, acc = a;
		age = 0.f;
		active = true;
		sDrop = 1.f;
		tDip = 1.f;
		sPh = 0.f; // the sub starts at its zero crossing: a clean, punchy start
		sPhM = 0.f;
		strP.model = gmodel(p.bodyModel);
		strP.timbre = p.bodyChar, strP.bite = p.bodyDetune;
		str.target = voct + p.bodyOct;
		if (!str.started)
			str.pitch = str.target, str.started = true;
		if (!glide)
			str.pitch = str.target;
		str.gate = true;
		if (isString(p.bodyModel))
			str.strike(strP, v, a);
	}
	void noteOff() {
		gate = false;
		str.gate = false;
	}
	static bool isString(int m) { return m >= B_UPRIGHT; }
	static int gmodel(int m) {
		switch (m) {
			case B_UPRIGHT: return ggrund::UPRIGHT;
			case B_PICK: return ggrund::PICK;
			case B_SLAP: return ggrund::SLAP;
			default: return ggrund::FINGER;
		}
	}

	/** One sample. glideK: 1 = no glide. sub: the SUB layer (enveloped, for the SUB out and SUB › FX); the return
	 *  value: BODY and TOP after the filter, and the SUB, all enveloped (the SUB is in both). */
	float process(const Params& p, const Mod& m, float glideK, float& sub) {
		float dt = 1.f / fs;
		pitch += (target - pitch) * glideK;
		age += dt;
		float tA = knobTime(p.aA), tD = knobTime(p.aD), tR = knobTime(p.aR);
		float ae = aenv.process(gate, tA, tD, p.aS, tR, dt);
		float fe = fenv.process(gate, knobTime(p.fA), knobTime(p.fD), p.fS, knobTime(p.fR), dt);
		lastEnv = ae;
		if (!gate && aenv.stage == 0) {
			active = false;
			sub = 0.f;
			outSub = outBody = outTop = 0.f;
			return 0.f;
		}
		float semis = m.pitch;
		float base = pitch + semis / 12.f;

		// ---------------- SUB
		float s = 0.f;
		{
			float shape = clampf(p.subShape + m.subShape, 0.f, 1.f);
			float dropT = p.subModel == S_808 ? 0.015f + 0.25f * shape : 0.04f;
			sDrop *= std::exp(-dt / dropT);
			float penv = p.subModel == S_808 ? std::max(p.subPenv, 0.f) : p.subPenv;
			float f = C4 * std::pow(2.f, base + p.subOct + 2.f * penv * sDrop);
			float d = f * dt;
			sPh = wrap(sPh + d);
			switch (p.subModel) {
				default:
				case S_SINE: {
					float y = std::sin(2.f * PI * sPh);
					if (shape < 0.5f) {
						float k = 1.f + 10.f * shape;
						y = sat(y * k) / sat(k);
					} else {
						float k = 1.f + 5.f * (shape - 0.5f) * 2.f;
						y = std::sin(0.5f * PI * k * y);
					}
					s = y;
					break;
				}
				case S_808: s = std::sin(2.f * PI * sPh); break;
				case S_TRI: {
					float sk = 0.5f + 0.45f * shape; // the peak moves: triangle to a ramp
					s = sPh < sk ? -1.f + 2.f * sPh / sk : 1.f - 2.f * (sPh - sk) / (1.f - sk);
					break;
				}
				case S_SQUARE: {
					float y = sqBl(sPh, d, 0.5f - 0.4f * shape);
					float a = 1.f - std::exp(-2.f * PI * std::min(f * 3.f, 0.4f * fs) * dt);
					sSqLp1 += (y - sSqLp1) * a;
					sSqLp2 += (sSqLp1 - sSqLp2) * a;
					s = 1.3f * sSqLp2;
					break;
				}
				case S_CLEANFM: {
					sPhM = wrap(sPhM + d * (shape > 0.6f ? 2.f : 1.f));
					s = std::sin(2.f * PI * sPh + 2.2f * shape * std::sin(2.f * PI * sPhM));
					break;
				}
			}
			float dr = clampf(p.subDrive, 0.f, 1.f);
			if (dr > 0.f) {
				float k = 1.f + 9.f * dr;
				s = sat(s * k) / sat(k) * (1.f + 0.2f * dr);
			}
			s = sTone.process(s, p.subTone + m.subTone, fs);
			s *= clampf(p.subLevel + m.subLevel, 0.f, 1.2f);
		}

		// ---------------- BODY
		float b = 0.f;
		float bl = clampf(p.bodyLevel + m.bodyLevel, 0.f, 1.2f);
		if (bl > 0.f || isString(p.bodyModel)) {
			float ch = clampf(p.bodyChar + m.bodyChar, 0.f, 1.f), det = clampf(p.bodyDetune + m.bodyDetune, 0.f, 1.f);
			float f = C4 * std::pow(2.f, base + p.bodyOct);
			switch (p.bodyModel) {
				default:
				case B_ANALOG: {
					float y = o1.process(f * dt, ch);
					if (det > 0.001f)
						y = 0.62f * (y + o2.process(f * std::pow(2.f, (0.03f + 0.5f * det * det) / 12.f) * dt, ch));
					b = y;
					break;
				}
				case B_REESE: {
					// four saws spread by DETUNE, drifting slowly against each other; CHARACTER: saws › hollow squares
					static const float SP[4] = {-1.f, -0.33f, 0.33f, 1.f};
					float spread = 0.02f + 0.9f * det * det;
					float y = 0.f;
					for (int i = 0; i < 4; i++) {
						rDrift[i] += (noise() * 0.5f - rDrift[i]) * dt * 0.7f;
						float fi = f * std::pow(2.f, (SP[i] * spread + rDrift[i] * 0.06f * ch) / 12.f);
						float di = fi * dt;
						rPh[i] = wrap(rPh[i] + di);
						y += (1.f - ch) * sawBl(rPh[i], di) + ch * 0.8f * sqBl(rPh[i], di, 0.5f);
					}
					b = 0.33f * y;
					break;
				}
				case B_ACID: {
					float y = (1.f - ch) * o1.process(f * dt, 0.333f) + ch * o2.process(f * dt, 0.667f);
					float fc = 120.f * std::pow(2.f, det * 6.f + fe * 3.5f * (0.6f + 0.4f * vel) + (acc ? 1.f : 0.f));
					b = 0.9f * acidF.process(y, fc, 0.72f + (acc ? 0.15f : 0.f), fs, gmono::DIODE);
					break;
				}
				case B_UPRIGHT:
				case B_EBASS:
				case B_PICK:
				case B_SLAP: {
					strP.model = gmodel(p.bodyModel);
					strP.timbre = ch, strP.bite = det;
					strP.tone = 1.f, strP.res = 0.f, strP.fenv = 0.f, strP.drive = 0.f;
					strP.atk = 0.f, strP.dec = 0.6f, strP.sus = 1.f, strP.rel = 0.35f;
					str.target = pitch + semis / 12.f + p.bodyOct;
					b = (str.active || str.gate) ? 1.4f * str.process(strP, strIn, glideK) : 0.f;
					break;
				}
			}
			b = bTone.process(b, p.bodyTone + m.bodyTone, fs) * bl;
		}

		// ---------------- TOP
		float t = 0.f;
		float tl = clampf(p.topLevel + m.topLevel, 0.f, 1.2f);
		if (tl > 0.f) {
			float g = clampf(p.topGrowl + m.topGrowl, 0.f, 1.f), mo = clampf(p.topMotion + m.topMotion, 0.f, 1.f);
			float f = C4 * std::pow(2.f, base + p.topOct);
			float d = f * dt;
			switch (p.topModel) {
				default:
				case T_FMGROWL: {
					float ratio = 0.5f + 2.5f * mo;
					tPhM = wrap(tPhM + d * ratio);
					tPh = wrap(tPh + d);
					float y = std::sin(2.f * PI * tPh + 8.f * g * g * std::sin(2.f * PI * tPhM));
					t = sat(1.6f * y);
					break;
				}
				case T_WAVETABLE: {
					tPh = wrap(tPh + d);
					t = table ? table->read(g, tPh) : std::sin(2.f * PI * tPh);
					break;
				}
				case T_WOBBLE: {
					static const float DIVB[5] = {2.f, 1.f, 0.5f, 0.25f, 0.125f}; // 1/2 … 1/32 in beats
					int di = std::min(4, (int) (mo * 5.f));
					float rate = 1.f / (DIVB[di] * std::max(0.05f, m.beatSec));
					tLfo = wrap(tLfo + rate * dt);
					float w = 0.5f - 0.5f * std::cos(2.f * PI * tLfo);
					tPh = wrap(tPh + d);
					float y = sawBl(tPh, d) * 0.7f + 0.5f * sqBl(tPh, d, 0.5f);
					float fc = f * (1.5f + 30.f * w * g + 2.f * (1.f - g));
					float bp, hp;
					float lp = fA.process(y, fc, 1.2f + 3.f * g, fs, bp, hp);
					t = 1.2f * lp;
					break;
				}
				case T_FORMANT: {
					// vowels O, A, E, I (first two formants, Hz), blended by GROWL; MOTION lets the vowel move by itself
					static const float F1[4] = {450.f, 750.f, 500.f, 300.f}, F2[4] = {800.f, 1200.f, 1800.f, 2300.f};
					tVow = wrap(tVow + (0.1f + 3.f * mo) * dt);
					float v = clampf(g + (mo > 0.02f ? 0.25f * mo * std::sin(2.f * PI * tVow) : 0.f), 0.f, 1.f) * 3.f;
					int vi = std::min(2, (int) v);
					float vf = v - vi;
					float f1 = F1[vi] + (F1[vi + 1] - F1[vi]) * vf, f2 = F2[vi] + (F2[vi + 1] - F2[vi]) * vf;
					tPh = wrap(tPh + d);
					float y = sawBl(tPh, d);
					float b1, b2, h;
					fA.process(y, f1, 6.f, fs, b1, h);
					fB.process(y, f2, 8.f, fs, b2, h);
					t = 1.6f * b1 + 1.2f * b2 + 0.15f * y;
					break;
				}
				case T_NOISE: {
					float bp, hp;
					float fc = f * (1.f + 15.f * g * g);
					fA.process(noise(), fc, 0.7f + 20.f * mo * mo, fs, bp, hp);
					t = bp * (1.2f + 2.f * mo);
					break;
				}
				case T_HOOVER: {
					tDip *= std::exp(-dt / 0.12f);
					float dip = -mo * 0.5f * tDip; // octaves: the classic swoop up into the note
					float y = 0.f;
					static const float DT[3] = {-1.f, 0.f, 1.f};
					tLfo = wrap(tLfo + 4.3f * dt);
					for (int i = 0; i < 3; i++) {
						float fi = f * std::pow(2.f, dip + DT[i] * (0.04f + 0.25f * g) / 12.f);
						float di = fi * dt;
						tPh3[i] = wrap(tPh3[i] + di);
						float pw = 0.5f + 0.35f * g * std::sin(2.f * PI * (tLfo + i * 0.33f));
						y += 0.55f * sawBl(tPh3[i], di) + 0.45f * sqBl(tPh3[i], di, pw);
					}
					t = 0.42f * y;
					break;
				}
			}
			t = tTone.process(t, p.topTone + m.topTone, fs) * tl;
		}

		// ---------------- filter: BODY and TOP by their FILTER knob, the SUB stays clean
		float into = b * p.bodyFsend + t * p.topFsend;
		float dry = b * (1.f - p.bodyFsend) + t * (1.f - p.topFsend);
		float ve = 1.f - p.fVel + p.fVel * vel;
		float oct = std::log2(20.f) + 9.96578f * clampf(p.cutoff, 0.f, 1.f) // 20 Hz · 1000^x
		            + clampf(p.fenv, -1.f, 1.f) * 7.f * fe * ve + p.key * (base + 2.f) + m.cutoff + (acc ? p.accent : 0.f);
		float fc = std::pow(2.f, clampf(oct, 3.f, 15.f));
		float res = clampf(p.res + m.res + (acc ? 0.15f * p.accent : 0.f), 0.f, 1.f);
		float xin = into;
		if (p.fdrive > 0.f)
			xin = sat(xin * (1.f + 6.f * p.fdrive)) / (1.f + p.fdrive);
		float y = filt.process(xin, fc, res, fs, p.ftype) + dry;
		float amp = ae * (0.55f + 0.45f * vel) * (acc ? 1.f + 0.6f * p.accent : 1.f);
		// declick: a new strike while sounding (the old value fades in ~3 ms)
		float sum = (y + s) * amp;
		if (jump != 0.f) {
			sum += jump;
			jump *= declickK;
			if (std::fabs(jump) < 1e-5f)
				jump = 0.f;
		}
		prev = sum;
		sub = s * amp;
		outSub = s, outBody = b, outTop = t;
		if (!std::isfinite(sum)) {
			filt.reset();
			acidF.reset();
			sum = 0.f, sub = 0.f;
		}
		return sum;
	}
};

// ------------------------------------------------------------------------------------------------ the LFO
enum LfoShape { L_SINE, L_TRI, L_SAWUP, L_SAWDN, L_SQUARE, L_SH, NUM_LSHAPES };
static const char* const LSHAPE_NAMES[NUM_LSHAPES] = {"SINE", "TRIANGLE", "SAW UP", "SAW DOWN", "SQUARE", "S&H"};
/** The synced rates, slow → fast, in beats (quarter notes): 1 bar to 1/64, each plain, dotted and triplet. */
static const int NUM_RATES = 19;
static const float RATE_BEATS[NUM_RATES] = {4.f,   3.f,    2.f,   4.f / 3.f, 1.5f,      1.f,     2.f / 3.f,
                                            0.75f, 0.5f,   1.f / 3.f, 0.375f, 0.25f,    1.f / 6.f, 0.1875f,
                                            0.125f, 1.f / 12.f, 0.09375f, 0.0625f, 1.f / 24.f};
static const char* const RATE_NAMES[NUM_RATES] = {"1 BAR", "1/2 ·", "1/2",  "1/2 T", "1/4 ·", "1/4",  "1/4 T",
                                                  "1/8 ·", "1/8",   "1/8 T", "1/16 ·", "1/16", "1/16 T", "1/32 ·",
                                                  "1/32", "1/32 T", "1/64 ·", "1/64", "1/64 T"};
inline int rateIndex(float k) { return std::min(NUM_RATES - 1, std::max(0, (int) std::round(clampf(k, 0.f, 1.f) * (NUM_RATES - 1)))); }
inline float freeHz(float k) { return 0.02f * std::pow(1500.f, clampf(k, 0.f, 1.f)); } // 0.02 .. 30 Hz
inline int shapeIndex(float k) { return std::min(NUM_LSHAPES - 1, std::max(0, (int) std::round(clampf(k, 0.f, 1.f) * (NUM_LSHAPES - 1)))); }

struct Lfo {
	float phase = 0.f, last = 0.f, sh = 0.f;
	uint32_t rng = 0xabcdefu;
	/** The value -1..1 at phase. */
	float value(int shape) {
		float ph = phase;
		switch (shape) {
			default:
			case L_SINE: return std::sin(2.f * PI * ph);
			case L_TRI: return 1.f - 4.f * std::fabs(wrap(ph + 0.25f) - 0.5f);
			case L_SAWUP: return 2.f * ph - 1.f;
			case L_SAWDN: return 1.f - 2.f * ph;
			case L_SQUARE: return ph < 0.5f ? 1.f : -1.f;
			case L_SH: return sh;
		}
	}
	/** Free running. */
	float step(float hz, float dt, int shape) {
		float old = phase;
		phase = wrap(phase + hz * dt);
		if (phase < old)
			newCycle();
		return last = value(shape);
	}
	/** In time: the phase set from the clock's position (16ths counted, the fraction of the current one). */
	float locked(double sixteenths, float beats, int shape) {
		float old = phase;
		double cyc = sixteenths / (beats * 4.0);
		phase = (float) (cyc - std::floor(cyc));
		if (phase < old - 0.5f)
			newCycle();
		return last = value(shape);
	}
	void newCycle() {
		rng ^= rng << 13, rng ^= rng >> 17, rng ^= rng << 5;
		sh = (int32_t) rng * 4.6566e-10f;
	}
};

/** The LFO targets (the three dropdowns). */
enum Target {
	TG_NONE, TG_CUTOFF, TG_RES, TG_PITCH, TG_SUBLVL, TG_BODYLVL, TG_TOPLVL, TG_SUBTONE, TG_BODYTONE, TG_TOPTONE,
	TG_SUBSHAPE, TG_DETUNE, TG_CHAR, TG_GROWL, TG_MOTION, TG_FX1, TG_FX2, TG_FX3, TG_FX4, TG_SUBFX, TG_WET, NUM_TARGETS
};
static const char* const TARGET_NAMES[NUM_TARGETS] = {
    "OFF",       "CUTOFF",    "RES",       "PITCH",     "SUB LEVEL", "BODY LEVEL", "TOP LEVEL",
    "SUB TONE",  "BODY TONE", "TOP TONE",  "SUB SHAPE", "DETUNE",    "CHARACTER",  "GROWL",
    "MOTION",    "FX 1",      "FX 2",      "FX 3",      "FX 4",      "SUB › FX",   "DRY / WET"};

} // namespace beben
