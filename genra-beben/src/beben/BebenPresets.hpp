// SPDX-License-Identifier: GPL-3.0-only
// BEBEN – the factory presets, by kind of bass (not by genre): GENRA MONO's and GRUND's presets taken over into the
// layers (the sound is BEBEN's, close to the original), plus BEBEN's own for what is new (808, Reese, growl, wobble,
// formant, hoover, wavetable). The output levels come from tools: BebenGains.hpp (test/beben_test.cpp gains).
#pragma once
#include "BebenIds.hpp"
#include "../../genra/mono/MonoPresets.hpp"
#include "../../genra/grund/GrundPresets.hpp"
#include <cstring>
#include <string>
#include <vector>

namespace beben {

struct GainOf {
	const char* name;
	float gain;
};
#include "BebenGains.hpp"

/** The kinds of bass, in the menu's order. */
static const char* const KINDS[] = {"808 / SUB", "REESE", "ACID", "ANALOG", "FINGER", "PICK", "SLAP",
                                    "UPRIGHT",   "FM",    "GROWL / WOBBLE", "WAVETABLE"};
static const int NUM_KINDS = (int) (sizeof(KINDS) / sizeof(KINDS[0]));

struct Preset {
	std::string kind, name;
	std::vector<float> v;
	float gain = 1.f;
};

inline float lfoKnobFromHz(float hz) { return clampf(std::log(std::max(hz, 0.02f) / 0.02f) / std::log(1500.f), 0.f, 1.f); }

/** An FX slot: effect, type, four knobs, on. */
inline void fxSlot(float* v, int s, int effect, int type, float k0, float k1, float k2, float k3, bool on = true) {
	v[FX_EFFECT + s] = (float) effect, v[FX_TYPE + s] = (float) type, v[FX_ON + s] = on ? 1.f : 0.f;
	v[FX_K + s * 4] = k0, v[FX_K + s * 4 + 1] = k1, v[FX_K + s * 4 + 2] = k2, v[FX_K + s * 4 + 3] = k3;
}

inline Preset fromMono(const gmono::Preset& mp) {
	Preset p;
	p.name = mp.name;
	std::string st = mp.style, nm = mp.name;
	p.kind = st == "SUB" ? "808 / SUB" : st == "ACID" || (int) mp.ftype == gmono::DIODE ? "ACID"
	         : nm.find("REESE") != std::string::npos ? "REESE"
	         : nm.find("WOBBLE") != std::string::npos ? "GROWL / WOBBLE" : "ANALOG";
	p.v.resize(NUM_PARAMS);
	float* v = p.v.data();
	defaults(v);
	v[BODY_MODEL] = B_ANALOG, v[BODY_CHAR] = mp.wave1, v[BODY_LEVEL] = mp.level1;
	if (std::fabs(mp.tune2) >= 0.9f) { // VCO2 an octave away: the SUB layer
		v[SUB_MODEL] = mp.wave2 < 0.2f ? S_TRI : S_SQUARE, v[SUB_LEVEL] = mp.level2, v[SUB_OCT] = mp.tune2 < 0.f ? -1.f : 1.f;
		v[BODY_DETUNE] = 0.08f;
	} else {
		v[SUB_LEVEL] = 0.f;
		v[BODY_DETUNE] = clampf(std::fabs(mp.tune2 - mp.tune1) * 2.f, 0.f, 1.f);
	}
	v[GLIDE] = mp.glide, v[FTYPE] = mp.ftype, v[CUTOFF] = mp.cutoff, v[RES] = mp.res, v[FENV] = mp.egAmt;
	v[FDRIVE] = mp.drive, v[KEY] = mp.keytrk;
	v[FA] = mp.fA, v[FD] = mp.fD, v[FS] = mp.fS, v[FR] = mp.fR, v[AA] = mp.aA, v[AD] = mp.aD, v[AS] = mp.aS, v[AR] = mp.aR;
	v[LFO_SYNC] = 0.f, v[LFO_RATE] = lfoKnobFromHz(0.05f * std::pow(1000.f, mp.rate));
	v[LFO_SHAPE] = mp.lfoTri > 0.5f ? 0.2f : 0.8f; // triangle or square
	v[LFO_DEST] = TG_PITCH, v[LFO_AMT] = 0.25f * mp.lfoPitch;
	v[LFO_DEST2] = TG_CUTOFF, v[LFO_AMT2] = 0.5f * mp.lfoFilter;
	if (mp.width > 0.05f)
		fxSlot(v, 2, E_MOD, 0, 0.25f, 0.5f, 0.1f, 0.6f * mp.width);
	return p;
}

inline Preset fromGrund(const ggrund::Preset& gp) {
	Preset p;
	p.name = gp.name;
	p.v.resize(NUM_PARAMS);
	float* v = p.v.data();
	defaults(v);
	v[SUB_LEVEL] = gp.sub, v[SUB_OCT] = -1.f, v[SUB_MODEL] = S_SINE;
	v[BODY_CHAR] = gp.timbre, v[BODY_DETUNE] = gp.bite, v[BODY_LEVEL] = 0.85f;
	switch (gp.model) {
		case ggrund::UPRIGHT: case ggrund::ARCO: v[BODY_MODEL] = B_UPRIGHT, p.kind = "UPRIGHT"; break;
		case ggrund::FINGER: case ggrund::FRETLESS: v[BODY_MODEL] = B_EBASS, p.kind = "FINGER"; break;
		case ggrund::PICK: v[BODY_MODEL] = B_PICK, p.kind = "PICK"; break;
		case ggrund::SLAP: v[BODY_MODEL] = B_SLAP, p.kind = "SLAP"; break;
		case ggrund::REESE: v[BODY_MODEL] = B_REESE, p.kind = "REESE"; break;
		case ggrund::FM:
			v[BODY_LEVEL] = 0.f, v[TOP_MODEL] = T_FMGROWL, v[TOP_LEVEL] = 0.85f;
			v[TOP_GROWL] = 0.25f + 0.45f * gp.bite, v[TOP_MOTION] = gp.timbre * gp.timbre, p.kind = "FM";
			break;
		case ggrund::B808:
			v[BODY_LEVEL] = 0.f, v[SUB_MODEL] = S_808, v[SUB_OCT] = 0.f, v[SUB_LEVEL] = 0.9f;
			v[SUB_PENV] = 0.6f * gp.bite, v[SUB_DRIVE] = gp.timbre, v[SUB_SHAPE] = 0.3f, p.kind = "808 / SUB";
			break;
		default: v[BODY_MODEL] = B_ANALOG, v[BODY_CHAR] = 0.33f + 0.34f * gp.timbre, p.kind = "ANALOG"; break;
	}
	v[GLIDE] = gp.glide, v[VMODE] = gp.mode == ggrund::MODE_LEGATO ? 1.f : 0.f;
	v[CUTOFF] = gp.tone, v[RES] = gp.res, v[FENV] = gp.fenv, v[FD] = gp.fdec, v[FS] = 0.f, v[FDRIVE] = gp.drive;
	v[KEY] = gp.key, v[AA] = gp.atk, v[AD] = gp.dec, v[AS] = gp.sus, v[AR] = gp.rel;
	int s = 0;
	if (gp.comp > 0.05f)
		fxSlot(v, s++, E_DYN, 1, gp.comp, 0.5f, 0.4f, 0.5f);
	if (gp.fx.driveOn)
		fxSlot(v, s++, E_DRIVE, gp.fx.dType == ggrund::D_FUZZ ? 2 : gp.fx.dType == ggrund::D_TUBE ? 0 : 1, 0.4f, gp.fx.dTone, 0.2f, gp.fx.dMix);
	if (gp.chorus > 0.02f)
		fxSlot(v, s++, E_MOD, 0, gp.fx.choRate, gp.fx.choDepth, 0.1f, gp.chorus);
	if (gp.verb > 0.02f && s < 4)
		fxSlot(v, s++, E_SPACE, 0, gp.fx.vSize, 0.3f, gp.fx.vDamp, gp.verb);
	return p;
}

/** BEBEN's own (what MONO and GRUND did not have). */
inline std::vector<Preset> ownPresets() {
	std::vector<Preset> o;
	auto add = [&](const char* kind, const char* name) -> float* {
		Preset p;
		p.kind = kind, p.name = name;
		p.v.resize(NUM_PARAMS);
		defaults(p.v.data());
		o.push_back(p);
		return o.back().v.data();
	};
	float* v;
	v = add("808 / SUB", "808 BOOM");
	v[SUB_MODEL] = S_808, v[SUB_LEVEL] = 0.95f, v[SUB_PENV] = 0.5f, v[SUB_SHAPE] = 0.25f, v[SUB_DRIVE] = 0.25f;
	v[BODY_LEVEL] = 0.f, v[AS] = 1.f, v[AR] = 0.45f, v[GLIDE] = 0.35f, v[VMODE] = 1.f;
	v = add("808 / SUB", "808 DISTORTED");
	v[SUB_MODEL] = S_808, v[SUB_LEVEL] = 0.9f, v[SUB_PENV] = 0.45f, v[SUB_SHAPE] = 0.3f, v[SUB_DRIVE] = 0.75f;
	v[BODY_LEVEL] = 0.f, v[AS] = 1.f, v[AR] = 0.4f, v[GLIDE] = 0.3f, v[MACRO_SUBFX] = 1.f;
	fxSlot(v, 0, E_DRIVE, 0, 0.45f, 0.55f, 0.3f, 0.7f);
	v = add("808 / SUB", "DEEP SINE");
	v[SUB_MODEL] = S_SINE, v[SUB_LEVEL] = 0.95f, v[BODY_LEVEL] = 0.f, v[AS] = 1.f;
	v = add("808 / SUB", "CLEAN FM SUB");
	v[SUB_MODEL] = S_CLEANFM, v[SUB_SHAPE] = 0.45f, v[SUB_LEVEL] = 0.9f, v[BODY_LEVEL] = 0.f, v[AS] = 1.f;
	v = add("REESE", "NEURO REESE");
	v[BODY_MODEL] = B_REESE, v[BODY_DETUNE] = 0.65f, v[BODY_CHAR] = 0.3f, v[BODY_LEVEL] = 0.8f, v[SUB_LEVEL] = 0.7f;
	v[CUTOFF] = 0.6f, v[RES] = 0.3f, v[FENV] = 0.1f, v[LFO_SYNC] = 1.f, v[LFO_RATE] = 5.f / 18.f; // 1/4
	v[LFO_DEST] = TG_CUTOFF, v[LFO_AMT] = 0.35f, v[MACRO_SUBFX] = 0.f;
	fxSlot(v, 0, E_DRIVE, 2, 0.35f, 0.6f, 0.2f, 0.6f);
	fxSlot(v, 3, E_DYN, 0, 0.5f, 0.6f, 0.4f, 0.6f);
	v = add("REESE", "ROLLER REESE");
	v[BODY_MODEL] = B_REESE, v[BODY_DETUNE] = 0.4f, v[BODY_CHAR] = 0.1f, v[SUB_LEVEL] = 0.6f, v[CUTOFF] = 0.5f;
	v[LFO_SYNC] = 1.f, v[LFO_RATE] = 8.f / 18.f, v[LFO_DEST] = TG_DETUNE, v[LFO_AMT] = 0.2f; // 1/8
	fxSlot(v, 2, E_MOD, 0, 0.2f, 0.4f, 0.1f, 0.4f);
	v = add("ACID", "ACID SQUELCH");
	v[BODY_MODEL] = B_ACID, v[BODY_DETUNE] = 0.25f, v[BODY_CHAR] = 0.f, v[SUB_LEVEL] = 0.f, v[CUTOFF] = 0.85f;
	v[RES] = 0.f, v[FENV] = 0.f, v[FD] = 0.3f, v[FS] = 0.f, v[AD] = 0.35f, v[AS] = 0.6f, v[GLIDE] = 0.25f;
	fxSlot(v, 0, E_DRIVE, 1, 0.3f, 0.7f, 0.2f, 0.5f);
	fxSlot(v, 2, E_SPACE, 2, 0.35f, 0.35f, 0.6f, 0.2f);
	v = add("GROWL / WOBBLE", "RIDDIM GROWL");
	v[SUB_LEVEL] = 0.8f, v[BODY_LEVEL] = 0.f, v[TOP_MODEL] = T_FMGROWL, v[TOP_LEVEL] = 0.8f, v[TOP_GROWL] = 0.5f;
	v[TOP_MOTION] = 0.45f, v[CUTOFF] = 0.7f, v[RES] = 0.25f, v[FENV] = 0.f;
	v[LFO_SYNC] = 1.f, v[LFO_RATE] = 9.f / 18.f, v[LFO_DEST] = TG_GROWL, v[LFO_AMT] = 0.45f; // 1/8 T
	v[LFO_DEST2] = TG_CUTOFF, v[LFO_AMT2] = 0.3f;
	fxSlot(v, 0, E_DRIVE, 2, 0.5f, 0.6f, 0.2f, 0.7f);
	fxSlot(v, 3, E_DYN, 0, 0.7f, 0.7f, 0.5f, 0.5f);
	v = add("GROWL / WOBBLE", "WOBBLE 1/8");
	v[SUB_LEVEL] = 0.8f, v[BODY_LEVEL] = 0.f, v[TOP_MODEL] = T_WOBBLE, v[TOP_LEVEL] = 0.85f, v[TOP_GROWL] = 0.7f;
	v[TOP_MOTION] = 0.5f, v[CUTOFF] = 0.85f, v[FENV] = 0.f;
	fxSlot(v, 0, E_DRIVE, 0, 0.4f, 0.6f, 0.2f, 0.6f);
	v = add("GROWL / WOBBLE", "YOI FORMANT");
	v[SUB_LEVEL] = 0.75f, v[BODY_LEVEL] = 0.f, v[TOP_MODEL] = T_FORMANT, v[TOP_LEVEL] = 0.9f, v[TOP_GROWL] = 0.2f;
	v[TOP_MOTION] = 0.f, v[CUTOFF] = 0.9f, v[FENV] = 0.f;
	v[LFO_SYNC] = 1.f, v[LFO_RATE] = 8.f / 18.f, v[LFO_SHAPE] = 0.4f, v[LFO_DEST] = TG_GROWL, v[LFO_AMT] = 0.6f;
	fxSlot(v, 0, E_DRIVE, 0, 0.3f, 0.6f, 0.2f, 0.5f);
	v = add("GROWL / WOBBLE", "HOOVER RAVE");
	v[SUB_LEVEL] = 0.5f, v[BODY_LEVEL] = 0.f, v[TOP_MODEL] = T_HOOVER, v[TOP_LEVEL] = 0.8f, v[TOP_GROWL] = 0.6f;
	v[TOP_MOTION] = 0.7f, v[CUTOFF] = 0.8f, v[FENV] = 0.1f, v[GLIDE] = 0.3f;
	fxSlot(v, 2, E_MOD, 0, 0.3f, 0.6f, 0.2f, 0.5f);
	fxSlot(v, 3, E_SPACE, 1, 0.5f, 0.3f, 0.5f, 0.2f);
	v = add("GROWL / WOBBLE", "TALKING SNARL");
	v[SUB_LEVEL] = 0.7f, v[BODY_LEVEL] = 0.f, v[TOP_MODEL] = T_NOISE, v[TOP_LEVEL] = 0.8f, v[TOP_GROWL] = 0.15f;
	v[TOP_MOTION] = 0.75f, v[CUTOFF] = 0.85f, v[FENV] = 0.f;
	v[LFO_SYNC] = 1.f, v[LFO_RATE] = 11.f / 18.f, v[LFO_DEST] = TG_GROWL, v[LFO_AMT] = 0.4f;
	fxSlot(v, 0, E_DRIVE, 3, 0.35f, 0.6f, 0.3f, 0.6f);
	v = add("WAVETABLE", "NEURO TABLE");
	v[SUB_LEVEL] = 0.75f, v[BODY_LEVEL] = 0.f, v[TOP_MODEL] = T_WAVETABLE, v[TOP_LEVEL] = 0.85f, v[TOP_GROWL] = 0.3f;
	v[TOP_MOTION] = 0.25f, v[CUTOFF] = 0.8f, v[FENV] = 0.f; // table 2 of 5: NEURO
	v[LFO_SYNC] = 1.f, v[LFO_RATE] = 8.f / 18.f, v[LFO_DEST] = TG_GROWL, v[LFO_AMT] = 0.5f;
	fxSlot(v, 0, E_DRIVE, 2, 0.35f, 0.6f, 0.2f, 0.6f);
	fxSlot(v, 3, E_DYN, 0, 0.6f, 0.6f, 0.4f, 0.5f);
	v = add("WAVETABLE", "VOWEL TABLE");
	v[SUB_LEVEL] = 0.7f, v[BODY_LEVEL] = 0.f, v[TOP_MODEL] = T_WAVETABLE, v[TOP_LEVEL] = 0.85f, v[TOP_GROWL] = 0.5f;
	v[TOP_MOTION] = 0.5f, v[CUTOFF] = 0.85f, v[FENV] = 0.f; // VOWEL
	v[LFO_SYNC] = 1.f, v[LFO_RATE] = 5.f / 18.f, v[LFO_SHAPE] = 0.2f, v[LFO_DEST] = TG_GROWL, v[LFO_AMT] = 0.45f;
	return o;
}

/** All factory presets, sorted by kind (built once). */
inline const std::vector<Preset>& factory() {
	static std::vector<Preset> all;
	if (!all.empty())
		return all;
	std::vector<Preset> raw = ownPresets();
	for (const gmono::Preset& mp : gmono::PRESETS)
		raw.push_back(fromMono(mp));
	for (const ggrund::Preset& gp : ggrund::PRESETS)
		raw.push_back(fromGrund(gp));
	for (int k = 0; k < NUM_KINDS; k++)
		for (Preset& p : raw)
			if (p.kind == KINDS[k]) {
				// the same name twice (MONO and GRUND both have a REESE): the second gets a number
				std::string n = p.name;
				int c = 2;
				for (bool clash = true; clash;) {
					clash = false;
					for (const Preset& q : all)
						if (q.name == n)
							clash = true;
					if (clash)
						n = p.name + " " + std::to_string(c++);
				}
				p.name = n;
				for (const GainOf& g : GAINS)
					if (p.name == g.name)
						p.gain = g.gain;
				all.push_back(p);
			}
	return all;
}

} // namespace beben
