// SPDX-License-Identifier: GPL-3.0-only
// BEBEN – the whole instrument without Rack: the voices (MONO, LEGATO or POLY with 4), the LFO with its three targets,
// the CV, the FX chain, SUB › FX and the SUB out. The module feeds it the parameter values and the jacks.
#pragma once
#include "BebenIds.hpp"
#include <atomic>

namespace beben {

enum VoiceMode { VM_MONO, VM_LEGATO, VM_POLY };

/** CV jacks that move knobs (volts). */
enum Cv { CV_SUB, CV_BODY, CV_TOP, CV_TONE, CV_CUT, CV_RES, CV_FX1, CV_FX2, CV_FX3, CV_FX4, NUM_CV };

struct EngineIn {
	int channels = 1;          // of V/OCT and GATE
	float voct[NVOICES] = {};  // V
	bool gate[NVOICES] = {};
	float vel[NVOICES] = {1.f, 1.f, 1.f, 1.f};
	bool acc = false;
	bool slideConnected = false, slide = false;
	float cv[NUM_CV] = {};     // volts (0 when unpatched)
	float extL = 0.f, extR = 0.f;
	double sixteenths = -1.0;  // the clock's position in 16ths (-1: no clock)
	float beatSec = 0.5f;      // one beat (from the clock, else 120 BPM)
	bool subOut = false;       // the SUB jack is patched: the SUB leaves L/R
};

struct EngineOut {
	float l = 0.f, r = 0.f, sub = 0.f, env = 0.f;
};

struct Engine {
	float fs = 48000.f;
	Voice voice[NVOICES];
	Lfo lfo;
	Chain chain;
	bool lastGate[NVOICES] = {};
	float lastVoct[NVOICES] = {};
	float glideT = -1.f, glideK = 1.f, glideFs = -1.f;
	int lastVoice = 0; // the voice played last (the scope, the note readout)
	float lfoOut = 0.f;
	int mode = VM_LEGATO;
	// the scope: the layers of the last voice, a window of 2 cycles (written by the audio thread)
	static const int SCOPE = 192;
	float scope[4][SCOPE] = {};
	int scopeW = 0;
	float scopeCnt = 0.f;
	std::atomic<int> scopeSeq{0};
	float noteVoct = -9.f; // the last note (for the display)
	const Table* table = nullptr;

	Engine() { setSampleRate(48000.f); }
	void setSampleRate(float sr) {
		fs = sr;
		for (Voice& v : voice)
			v.setSampleRate(sr);
		chain.setSampleRate(sr);
		glideFs = -1.f;
	}

	/** The LFO's contributions; amounts are -1..1. */
	void applyTarget(int tg, float x, Mod& m, float* fxAdd, float& subFx, float& wet) {
		switch (tg) {
			case TG_CUTOFF: m.cutoff += 4.f * x; break;
			case TG_RES: m.res += 0.5f * x; break;
			case TG_PITCH: m.pitch += 12.f * x; break;
			case TG_SUBLVL: m.subLevel += x; break;
			case TG_BODYLVL: m.bodyLevel += x; break;
			case TG_TOPLVL: m.topLevel += x; break;
			case TG_SUBTONE: m.subTone += x; break;
			case TG_BODYTONE: m.bodyTone += x; break;
			case TG_TOPTONE: m.topTone += x; break;
			case TG_SUBSHAPE: m.subShape += x; break;
			case TG_DETUNE: m.bodyDetune += x; break;
			case TG_CHAR: m.bodyChar += x; break;
			case TG_GROWL: m.topGrowl += x; break;
			case TG_MOTION: m.topMotion += x; break;
			case TG_FX1: case TG_FX2: case TG_FX3: case TG_FX4: fxAdd[tg - TG_FX1] += x; break;
			case TG_SUBFX: subFx += x; break;
			case TG_WET: wet += x; break;
			default: break;
		}
	}

	void process(const float* pv, const EngineIn& in, EngineOut& out) {
		Params p = paramsOf(pv);
		mode = std::min(2, std::max(0, (int) std::round(pv[VMODE])));
		float dt = 1.f / fs;

		// ---------------- LFO
		int shape = shapeIndex(pv[LFO_SHAPE]);
		bool sync = pv[LFO_SYNC] > 0.5f;
		if (sync)
			lfoOut = in.sixteenths >= 0.0 ? lfo.locked(in.sixteenths, RATE_BEATS[rateIndex(pv[LFO_RATE])], shape)
			                              : lfo.step(1.f / (RATE_BEATS[rateIndex(pv[LFO_RATE])] * in.beatSec), dt, shape);
		else
			lfoOut = lfo.step(freeHz(pv[LFO_RATE]), dt, shape);
		Mod m;
		m.beatSec = in.beatSec;
		float fxAdd[4] = {};
		float subFx = pv[MACRO_SUBFX], wet = pv[MACRO_WET];
		for (int i = 0; i < 3; i++) {
			int tg = std::min(NUM_TARGETS - 1, std::max(0, (int) std::round(pv[LFO_DEST + i])));
			float a = pv[LFO_AMT + i];
			if (tg != TG_NONE && std::fabs(a) > 1e-4f)
				applyTarget(tg, lfoOut * a, m, fxAdd, subFx, wet);
		}
		// ---------------- CV (±5 V = ± half the range; CUT 1 V/oct)
		m.subLevel += 0.1f * in.cv[CV_SUB], m.bodyLevel += 0.1f * in.cv[CV_BODY], m.topLevel += 0.1f * in.cv[CV_TOP];
		m.subTone += 0.1f * in.cv[CV_TONE], m.bodyTone += 0.1f * in.cv[CV_TONE], m.topTone += 0.1f * in.cv[CV_TONE];
		m.cutoff += in.cv[CV_CUT];
		m.res += 0.1f * in.cv[CV_RES];
		for (int s = 0; s < 4; s++)
			fxAdd[s] += 0.1f * in.cv[CV_FX1 + s];

		// ---------------- notes
		float gs = glideSeconds(pv[GLIDE]);
		bool slideOn = in.slideConnected && in.slide;
		if (slideOn)
			gs = std::max(gs, 0.04f);
		if (gs != glideT || fs != glideFs)
			glideT = gs, glideFs = fs, glideK = gs > 1e-4f ? 1.f - std::exp(-1.f / (gs * fs)) : 1.f;
		bool glide = in.slideConnected ? slideOn : gs > 1e-3f;
		if (mode == VM_POLY) {
			int n = std::min(NVOICES, std::max(1, in.channels));
			for (int c = 0; c < NVOICES; c++) {
				bool g = c < n && in.gate[c];
				Voice& v = voice[c];
				if (g && !lastGate[c]) {
					v.noteOn(in.voct[c], in.vel[c], in.acc, false, glide, p);
					lastVoice = c, noteVoct = in.voct[c];
				} else if (!g && lastGate[c])
					v.noteOff();
				if (g)
					v.target = in.voct[c];
				lastGate[c] = g;
			}
		} else {
			bool g = in.gate[0];
			Voice& v = voice[0];
			if (g && !lastGate[0]) {
				bool tie = (mode == VM_LEGATO || slideOn) && v.active && v.aenv.stage != 0 && v.aenv.stage != 3;
				v.noteOn(in.voct[0], in.vel[0], in.acc, tie, glide, p);
				lastVoice = 0, noteVoct = in.voct[0];
			} else if (!g && lastGate[0])
				v.noteOff();
			if (g) {
				v.target = in.voct[0];
				if (std::fabs(in.voct[0] - lastVoct[0]) > 1e-4f)
					noteVoct = in.voct[0];
			}
			lastGate[0] = g;
			lastVoct[0] = in.voct[0];
			for (int c = 1; c < NVOICES; c++) // a switch from POLY: the others let go
				if (voice[c].gate)
					voice[c].noteOff(), lastGate[c] = false;
		}

		// ---------------- the voices
		float sum = 0.f, sub = 0.f, env = 0.f;
		for (int c = 0; c < NVOICES; c++) {
			Voice& v = voice[c];
			if (!v.active && !v.gate)
				continue;
			v.table = table;
			float s = 0.f;
			sum += v.process(p, m, glide ? glideK : 1.f, s);
			sub += s;
			env = std::max(env, v.lastEnv);
		}
		// the scope: the last voice's layers, about two cycles in the window
		{
			Voice& v = voice[lastVoice];
			float f = C4 * std::pow(2.f, v.pitch);
			float step = std::max(1.f, 2.f * fs / std::max(f, 10.f) / SCOPE);
			scopeCnt += 1.f;
			if (scopeCnt >= step) {
				scopeCnt -= step;
				scope[0][scopeW] = v.outSub, scope[1][scopeW] = v.outBody, scope[2][scopeW] = v.outTop;
				scope[3][scopeW] = v.outSub + v.outBody + v.outTop;
				if (++scopeW >= SCOPE)
					scopeW = 0, scopeSeq++;
			}
		}

		// ---------------- FX: SUB › FX, the chain, DRY / WET
		for (int s = 0; s < 4; s++) {
			Slot& sl = chain.slot[s];
			sl.on = pv[FX_ON + s] > 0.5f;
			sl.effect = std::min(NUM_EFFECTS - 1, std::max(0, (int) std::round(pv[FX_EFFECT + s])));
			sl.type = std::min(TYPE_COUNT[sl.effect] - 1, std::max(0, (int) std::round(pv[FX_TYPE + s])));
			for (int k = 0; k < 4; k++)
				sl.k[k] = pv[FX_K + s * 4 + k];
			sl.amount = clampf(pv[MACRO_FX + s] + fxAdd[s], 0.f, 1.f);
		}
		subFx = clampf(subFx, 0.f, 1.f);
		wet = clampf(wet, 0.f, 1.f);
		float rest = sum - sub; // BODY and TOP
		float fxIn = rest + (in.subOut ? 0.f : sub * subFx);
		float bypass = in.subOut ? 0.f : sub * (1.f - subFx);
		float l = fxIn + in.extL * 0.2f, r = fxIn + in.extR * 0.2f;
		chain.process(l, r, wet);
		out.l = l + bypass, out.r = r + bypass;
		out.sub = sub;
		out.env = env;
	}
};

} // namespace beben
