// SPDX-License-Identifier: GPL-3.0-only
// BEBEN – the parameters (their order is the order of a preset's values) and their defaults. Plain C++.
#pragma once
#include "BebenDsp.hpp"
#include "BebenFx.hpp"

namespace beben {

enum ParamId {
	SUB_MODEL, SUB_LEVEL, SUB_TONE, SUB_OCT, SUB_SHAPE, SUB_DRIVE, SUB_PENV,
	BODY_MODEL, BODY_LEVEL, BODY_TONE, BODY_OCT, BODY_DETUNE, BODY_CHAR, BODY_FSEND,
	TOP_MODEL, TOP_LEVEL, TOP_TONE, TOP_OCT, TOP_GROWL, TOP_MOTION, TOP_FSEND,
	FTYPE, CUTOFF, RES, FENV, FDRIVE, KEY,
	AA, AD, AS, AR, GLIDE, FA, FD, FS, FR, FVEL,
	LFO_RATE, LFO_SHAPE, LFO_SYNC, LFO_DEST, LFO_DEST2, LFO_DEST3, LFO_AMT, LFO_AMT2, LFO_AMT3,
	VMODE,
	FX_ON, FX_ON2, FX_ON3, FX_ON4,
	FX_EFFECT, FX_EFFECT2, FX_EFFECT3, FX_EFFECT4,
	FX_TYPE, FX_TYPE2, FX_TYPE3, FX_TYPE4,
	FX_K, FX_K_END = FX_K + 15, // slot s, knob k: FX_K + s * 4 + k
	MACRO_FX, MACRO_FX2, MACRO_FX3, MACRO_FX4, MACRO_SUBFX, MACRO_WET,
	NUM_PARAMS
};

/** The defaults of every parameter (a new BEBEN, and what a preset starts from). */
inline void defaults(float* v) {
	for (int i = 0; i < NUM_PARAMS; i++)
		v[i] = 0.f;
	v[SUB_MODEL] = S_SINE, v[SUB_LEVEL] = 0.7f, v[SUB_TONE] = 1.f, v[SUB_OCT] = 0.f, v[SUB_SHAPE] = 0.f;
	v[SUB_DRIVE] = 0.f, v[SUB_PENV] = 0.f;
	v[BODY_MODEL] = B_ANALOG, v[BODY_LEVEL] = 0.7f, v[BODY_TONE] = 1.f, v[BODY_OCT] = 0.f, v[BODY_DETUNE] = 0.2f;
	v[BODY_CHAR] = 0.33f, v[BODY_FSEND] = 1.f;
	v[TOP_MODEL] = T_FMGROWL, v[TOP_LEVEL] = 0.f, v[TOP_TONE] = 1.f, v[TOP_OCT] = 0.f, v[TOP_GROWL] = 0.3f;
	v[TOP_MOTION] = 0.3f, v[TOP_FSEND] = 1.f;
	v[FTYPE] = gmono::LADDER24, v[CUTOFF] = 0.55f, v[RES] = 0.15f, v[FENV] = 0.35f, v[FDRIVE] = 0.1f, v[KEY] = 0.3f;
	v[AA] = 0.f, v[AD] = 0.45f, v[AS] = 0.85f, v[AR] = 0.3f, v[GLIDE] = 0.f;
	v[FA] = 0.f, v[FD] = 0.4f, v[FS] = 0.1f, v[FR] = 0.3f, v[FVEL] = 0.3f;
	v[LFO_RATE] = 0.45f, v[LFO_SHAPE] = 0.f, v[LFO_SYNC] = 1.f;
	v[LFO_DEST] = TG_CUTOFF, v[LFO_DEST2] = TG_NONE, v[LFO_DEST3] = TG_NONE;
	v[LFO_AMT] = 0.f, v[LFO_AMT2] = 0.f, v[LFO_AMT3] = 0.f;
	v[VMODE] = 1.f; // LEGATO
	static const int EFF[4] = {E_DRIVE, E_EQ, E_MOD, E_DYN};
	for (int s = 0; s < 4; s++) {
		v[FX_ON + s] = 0.f;
		v[FX_EFFECT + s] = (float) EFF[s];
		v[FX_TYPE + s] = 0.f;
		for (int k = 0; k < 4; k++)
			v[FX_K + s * 4 + k] = KNOB_DEFAULTS[EFF[s]][k];
		v[MACRO_FX + s] = 1.f;
	}
	v[MACRO_SUBFX] = 0.f, v[MACRO_WET] = 1.f;
}

/** Glide: knob → seconds (as GRUND). */
inline float glideSeconds(float k) { return 0.5f * k * k; }

/** The engine's knobs from the parameter values. */
inline Params paramsOf(const float* v) {
	Params p;
	auto I = [&](int id, int n) { return std::min(n - 1, std::max(0, (int) std::round(v[id]))); };
	p.subModel = I(SUB_MODEL, NUM_SUB), p.subLevel = v[SUB_LEVEL], p.subTone = v[SUB_TONE];
	p.subOct = (int) std::round(v[SUB_OCT]), p.subShape = v[SUB_SHAPE], p.subDrive = v[SUB_DRIVE], p.subPenv = v[SUB_PENV];
	p.bodyModel = I(BODY_MODEL, NUM_BODY), p.bodyLevel = v[BODY_LEVEL], p.bodyTone = v[BODY_TONE];
	p.bodyOct = (int) std::round(v[BODY_OCT]), p.bodyDetune = v[BODY_DETUNE], p.bodyChar = v[BODY_CHAR];
	p.bodyFsend = v[BODY_FSEND];
	p.topModel = I(TOP_MODEL, NUM_TOP), p.topLevel = v[TOP_LEVEL], p.topTone = v[TOP_TONE];
	p.topOct = (int) std::round(v[TOP_OCT]), p.topGrowl = v[TOP_GROWL], p.topMotion = v[TOP_MOTION];
	p.topFsend = v[TOP_FSEND];
	p.ftype = I(FTYPE, gmono::NUM_FILTERS), p.cutoff = v[CUTOFF], p.res = v[RES], p.fenv = v[FENV];
	p.fdrive = v[FDRIVE], p.key = v[KEY];
	p.aA = v[AA], p.aD = v[AD], p.aS = v[AS], p.aR = v[AR], p.glide = v[GLIDE];
	p.fA = v[FA], p.fD = v[FD], p.fS = v[FS], p.fR = v[FR], p.fVel = v[FVEL];
	return p;
}

} // namespace beben
