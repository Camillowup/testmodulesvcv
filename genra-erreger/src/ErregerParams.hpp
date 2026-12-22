// SPDX-License-Identifier: GPL-3.0-only
// The parameters of ERREGER and the bytes of the Virus TI's edit buffer they stand for (page A: 0.., B: 128.., 6E: 256..,
// 6F: 384..). Saved in patches: append only.
#pragma once
#include "ErregerLists.hpp"

enum { PA = 0, PB = 128, PC = 256, PD = 384 };

// X(id, byte, second byte or -1, lo, hi, default, name, list or nullptr, middle (shown as 0))
#define ERREGER_PARAMS(X) \
	X(LFO1SHAPE, PA + 68, -1, 0, 67, 0, "LFO 1 shape", &L_LFOSHAPE, 0) \
	X(LFO1DEST, PB + 79, -1, 0, 127, 0, "LFO 1 destination", &L_DEST, 0) \
	X(LFO1RATE, PA + 67, -1, 0, 127, 64, "LFO 1 rate", nullptr, 0) \
	X(LFO1AMT, PB + 80, -1, 0, 127, 64, "LFO 1 amount (to its destination)", nullptr, 64) \
	X(LFO2SHAPE, PA + 80, -1, 0, 67, 0, "LFO 2 shape", &L_LFOSHAPE, 0) \
	X(LFO2DEST, PB + 81, -1, 0, 127, 0, "LFO 2 destination", &L_DEST, 0) \
	X(LFO2RATE, PA + 79, -1, 0, 127, 64, "LFO 2 rate", nullptr, 0) \
	X(LFO2AMT, PB + 82, -1, 0, 127, 64, "LFO 2 amount (to its destination)", nullptr, 64) \
	X(LFO3SHAPE, PB + 8, -1, 0, 67, 0, "LFO 3 shape", &L_LFOSHAPE, 0) \
	X(LFO3DEST, PB + 11, -1, 0, 6, 0, "LFO 3 destination", &L_LFO3DEST, 0) \
	X(LFO3RATE, PB + 7, -1, 0, 127, 64, "LFO 3 rate", nullptr, 0) \
	X(LFO3AMT, PB + 12, -1, 0, 127, 0, "LFO 3 amount", nullptr, 0) \
	X(O1MODE, PC + 30, -1, 0, 7, 0, "Oscillator 1 model", &L_OSCMODE, 0) \
	X(O1SHAPE, PA + 17, -1, 0, 127, 64, "Osc 1 shape (hypersaw: density, wavetable: index)", nullptr, 0) \
	X(O1WAVE, PA + 19, -1, 0, 99, 0, "Osc 1 wave / wavetable", nullptr, 0) \
	X(O1PW, PA + 18, -1, 0, 127, 0, "Osc 1 pulse width (hypersaw: spread)", nullptr, 0) \
	X(O1SEMI, PA + 20, -1, 16, 112, 64, "Osc 1 semitones", nullptr, 64) \
	X(O1FORM, PC + 42, -1, 0, 127, 64, "Osc 1 formant shift (wavetable models)", nullptr, 64) \
	X(O1KEY, PA + 21, -1, 0, 127, 96, "Osc 1 key follow", nullptr, 64) \
	X(O2MODE, PC + 35, -1, 0, 7, 0, "Oscillator 2 model", &L_OSCMODE, 0) \
	X(O2SHAPE, PA + 22, -1, 0, 127, 64, "Osc 2 shape (hypersaw: density, wavetable: index)", nullptr, 0) \
	X(O2WAVE, PA + 24, -1, 0, 99, 0, "Osc 2 wave / wavetable", nullptr, 0) \
	X(O2PW, PA + 23, -1, 0, 127, 0, "Osc 2 pulse width (hypersaw: spread)", nullptr, 0) \
	X(O2SEMI, PA + 25, -1, 16, 112, 64, "Osc 2 semitones", nullptr, 64) \
	X(O2DET, PA + 26, -1, 0, 127, 32, "Osc 2 detune", nullptr, 0) \
	X(O2FM, PA + 27, -1, 0, 127, 0, "Osc 2 FM amount (hypersaw: sync frequency)", nullptr, 0) \
	X(O3MODE, PB + 41, -1, 0, 67, 0, "Oscillator 3", &L_OSC3, 0) \
	X(O3LEVEL, PB + 42, -1, 0, 127, 64, "Osc 3 level", nullptr, 0) \
	X(O3SEMI, PB + 43, -1, 16, 112, 64, "Osc 3 semitones", nullptr, 64) \
	X(O3DET, PB + 44, -1, 0, 127, 32, "Osc 3 detune", nullptr, 0) \
	X(SYNC, PA + 28, -1, 0, 1, 0, "Osc 2 sync", nullptr, 0) \
	X(OSCBAL, PA + 33, -1, 0, 127, 64, "Balance oscillator 1 / 2", nullptr, 64) \
	X(SUB, PA + 34, -1, 0, 127, 0, "Sub oscillator level", nullptr, 0) \
	X(NOISE, PA + 37, -1, 0, 127, 0, "Noise level", nullptr, 0) \
	X(RING, PA + 50, -1, 0, 127, 0, "Ring modulator level", nullptr, 0) \
	X(OSCVOL, PA + 36, -1, 0, 127, 64, "Oscillator volume (past the middle: saturation)", nullptr, 64) \
	X(PUNCH, PB + 36, -1, 0, 127, 64, "Punch", nullptr, 0) \
	X(COLOR, PA + 39, -1, 0, 127, 64, "Noise colour", nullptr, 64) \
	X(PAN, PA + 10, -1, 0, 127, 64, "Panorama", nullptr, 64) \
	X(F1TYPE, PA + 51, -1, 0, 7, 0, "Filter 1 type", &L_FILT1, 0) \
	X(F2TYPE, PA + 52, -1, 0, 3, 0, "Filter 2 type", &L_FILT2, 0) \
	X(CUT1, PA + 40, -1, 0, 127, 127, "Cutoff 1", nullptr, 0) \
	X(CUT2, PA + 41, -1, 0, 127, 64, "Cutoff 2 (linked: offset to cutoff 1)", nullptr, 64) \
	X(ROUTING, PA + 53, -1, 0, 3, 0, "Filter routing", &L_ROUTING, 0) \
	X(RES1, PA + 42, -1, 0, 127, 0, "Resonance 1", nullptr, 0) \
	X(RES2, PA + 43, -1, 0, 127, 0, "Resonance 2", nullptr, 0) \
	X(FENV1, PA + 44, -1, 0, 127, 0, "Envelope to filter 1", nullptr, 0) \
	X(FENV2, PA + 45, -1, 0, 127, 0, "Envelope to filter 2", nullptr, 0) \
	X(FBAL, PA + 48, -1, 0, 127, 64, "Filter balance", nullptr, 64) \
	X(SATUR, PA + 49, -1, 0, 14, 0, "Drive (saturation curve)", &L_SAT, 0) \
	X(FKEY, PA + 46, PA + 47, 0, 127, 64, "Filter key follow (both)", nullptr, 64) \
	X(FVEL, PB + 54, PB + 55, 0, 127, 64, "Velocity to filter envelope (both)", nullptr, 64) \
	X(FENV_A, PA + 54, -1, 0, 127, 0, "Filter envelope attack", nullptr, 0) \
	X(FENV_D, PA + 55, -1, 0, 127, 64, "Filter envelope decay", nullptr, 0) \
	X(FENV_S, PA + 56, -1, 0, 127, 64, "Filter envelope sustain", nullptr, 0) \
	X(FENV_SLOPE, PA + 57, -1, 0, 127, 64, "Filter envelope sustain slope", nullptr, 64) \
	X(FENV_R, PA + 58, -1, 0, 127, 32, "Filter envelope release", nullptr, 0) \
	X(AENV_A, PA + 59, -1, 0, 127, 0, "Amp envelope attack", nullptr, 0) \
	X(AENV_D, PA + 60, -1, 0, 127, 64, "Amp envelope decay", nullptr, 0) \
	X(AENV_S, PA + 61, -1, 0, 127, 127, "Amp envelope sustain", nullptr, 0) \
	X(AENV_SLOPE, PA + 62, -1, 0, 127, 64, "Amp envelope sustain slope", nullptr, 64) \
	X(AENV_R, PA + 63, -1, 0, 127, 32, "Amp envelope release", nullptr, 0) \
	X(UNIVOICES, PD + 120, -1, 0, 7, 0, "Unison voices", &L_UNISON, 0) \
	X(UNIDET, PD + 121, -1, 0, 127, 48, "Unison detune", nullptr, 0) \
	X(UNISPREAD, PD + 122, -1, 0, 127, 127, "Unison pan spread", nullptr, 0) \
	X(ARPMODE, PB + 15, PB + 1, 0, 7, 0, "Arpeggiator", &L_ARP, 0) \
	X(ARPOCT, PB + 3, -1, 0, 3, 0, "Arpeggiator octaves (0: one)", nullptr, 0) \
	X(ARPGATE, PB + 5, -1, 0, 127, 64, "Arpeggiator note length", nullptr, 64) \
	X(DISTTYPE, PB + 100, -1, 0, 25, 1, "Distortion type", &L_DIST, 0) \
	X(DIST_A, PB + 101, -1, 0, 127, 64, "Distortion intensity", nullptr, 0) \
	X(DIST_B, PC + 74, -1, 0, 127, 64, "Distortion tone", nullptr, 0) \
	X(CHARTYPE, PC + 26, -1, 0, 8, 0, "Character type", &L_CHAR, 0) \
	X(CHAR_A, PB + 97, -1, 0, 127, 64, "Character intensity", nullptr, 0) \
	X(CHAR_B, PB + 98, -1, 0, 127, 64, "Character tune", nullptr, 0) \
	X(CHOTYPE, PA + 103, -1, 0, 6, 1, "Chorus type", &L_CHORUS, 0) \
	X(CHO_A, PA + 105, PA + 104, 0, 127, 64, "Chorus mix", nullptr, 0) \
	X(CHO_B, PA + 106, -1, 0, 127, 30, "Chorus rate", nullptr, 0) \
	X(PHATYPE, PB + 84, -1, 0, 5, 3, "Phaser stages", &L_PHASER, 0) \
	X(PHA_A, PB + 85, -1, 0, 127, 64, "Phaser mix", nullptr, 0) \
	X(PHA_B, PB + 86, -1, 0, 127, 30, "Phaser rate", nullptr, 0) \
	X(DELTYPE, PA + 112, -1, 0, 22, 1, "Delay mode", &L_DELAY, 0) \
	X(DEL_A, PA + 113, -1, 0, 127, 30, "Delay send", nullptr, 0) \
	X(DEL_B, PA + 114, -1, 0, 127, 64, "Delay time (free; in time: ARP page, DELAY CLK)", nullptr, 0) \
	X(REVTYPE, PC + 3, -1, 0, 3, 3, "Reverb type", &L_REVERB, 0) \
	X(REV_A, PC + 2, -1, 0, 127, 30, "Reverb send", nullptr, 0) \
	X(REV_B, PC + 4, -1, 0, 127, 64, "Reverb time", nullptr, 0) \
	X(M1SRC, PB + 64, -1, 0, 39, 0, "Matrix 1 source", &L_SRC, 0) \
	X(M1DST, PB + 65, -1, 0, 127, 0, "Matrix 1 destination", &L_DEST, 0) \
	X(M1AMT, PB + 66, -1, 0, 127, 64, "Matrix 1 amount", nullptr, 64) \
	X(M2SRC, PB + 67, -1, 0, 39, 0, "Matrix 2 source", &L_SRC, 0) \
	X(M2DST, PB + 68, -1, 0, 127, 0, "Matrix 2 destination", &L_DEST, 0) \
	X(M2AMT, PB + 69, -1, 0, 127, 64, "Matrix 2 amount", nullptr, 64) \
	X(M3SRC, PB + 72, -1, 0, 39, 0, "Matrix 3 source", &L_SRC, 0) \
	X(M3DST, PB + 73, -1, 0, 127, 0, "Matrix 3 destination", &L_DEST, 0) \
	X(M3AMT, PB + 74, -1, 0, 127, 64, "Matrix 3 amount", nullptr, 64) \
	X(M4SRC, PB + 103, -1, 0, 39, 0, "Matrix 4 source", &L_SRC, 0) \
	X(M4DST, PB + 104, -1, 0, 127, 0, "Matrix 4 destination", &L_DEST, 0) \
	X(M4AMT, PB + 105, -1, 0, 127, 64, "Matrix 4 amount", nullptr, 64) \
	X(M5SRC, PB + 106, -1, 0, 39, 0, "Matrix 5 source", &L_SRC, 0) \
	X(M5DST, PB + 107, -1, 0, 127, 0, "Matrix 5 destination", &L_DEST, 0) \
	X(M5AMT, PB + 108, -1, 0, 127, 64, "Matrix 5 amount", nullptr, 64) \
	X(M6SRC, PB + 109, -1, 0, 39, 0, "Matrix 6 source", &L_SRC, 0) \
	X(M6DST, PB + 110, -1, 0, 127, 0, "Matrix 6 destination", &L_DEST, 0) \
	X(M6AMT, PB + 111, -1, 0, 127, 64, "Matrix 6 amount", nullptr, 64) \
	X(ARPPAT, PB + 2, -1, 0, 63, 0, "Arpeggiator pattern", nullptr, -1) \
	X(ARPCLK, PB + 17, -1, 1, 17, 4, "Arpeggiator clock", &L_ARPCLK, 0) \
	X(ARPHOLD, PB + 4, -1, 0, 1, 0, "Arpeggiator hold", nullptr, 0) \
	X(ARPSWING, PB + 6, -1, 0, 127, 0, "Arpeggiator swing", nullptr, 0) \
	X(LFO1CLK, PB + 18, -1, 0, 21, 0, "LFO 1 clock", &L_LFOCLK, 0) \
	X(LFO2CLK, PB + 19, -1, 0, 21, 0, "LFO 2 clock", &L_LFOCLK, 0) \
	X(LFO3CLK, PB + 21, -1, 0, 21, 0, "LFO 3 clock", &L_LFOCLK, 0) \
	X(INMODE, PD + 124, -1, 0, 2, 0, "EXT IN mode (dynamic: with the notes, static: always)", &L_INMODE, 0) \
	X(INSEL, PD + 125, -1, 0, 2, 1, "EXT IN channels", &L_INSEL, 0) \
	X(KEYMODE, PA + 94, -1, 0, 5, 0, "Key mode", &L_KEYMODE, 0) \
	X(VOLUME, PA + 91, -1, 0, 127, 100, "Sound volume", nullptr, 0) \
	X(PORTA, PA + 5, -1, 0, 127, 0, "Portamento", nullptr, 0) \
	X(BENDUP, PB + 26, -1, 0, 127, 66, "Bend range up (semitones)", nullptr, 64)

struct ParamDef {
	const char* key;
	int byte, byte2, lo, hi, def;
	const char* name;
	const NameList* list;
	int mid;
};
enum ErParam {
#define X(id, b, b2, lo, hi, def, name, list, mid) P_##id,
	ERREGER_PARAMS(X)
#undef X
	NUM_SOUND_PARAMS,
	// not bytes of the sound; append only
	P_DISTON = NUM_SOUND_PARAMS, P_CHARON, P_CHOON, P_PHAON, P_DELON, P_REVON,
	P_PAGE,      // the display's page
	P_CAT,       // the category of the preset list
	P_PRESETSEL, // the preset select (MIDI-MAP)
	P_LATENCY,   // blocks
	NUM_ALL_PARAMS
};
static const ParamDef DEFS[NUM_SOUND_PARAMS] = {
#define X(id, b, b2, lo, hi, def, name, list, mid) {#id, b, b2, lo, hi, def, name, list, mid},
    ERREGER_PARAMS(X)
#undef X
};

// what an effect's ON switches: the parameter that is 0 while the effect is off (reverb: its mode, no parameter)
static const int FX_GATE[6] = {P_DISTTYPE, P_CHAR_A, P_CHOTYPE, P_PHA_A, P_DELTYPE, -1};
static const int REVERB_MODE_BYTE = PC + 1;

/** A value as the panel and the tooltips show it. */
inline std::string valueText(const ParamDef& d, int v) {
	if (d.list) {
		for (int i = 0; i < d.list->n; i++)
			if ((d.list->values ? d.list->values[i] : i) == v)
				return d.list->names[i];
		return rack::string::f("%d", v);
	}
	if (d.lo == 0 && d.hi == 1)
		return v ? "ON" : "OFF";
	if (d.mid > 0)
		return rack::string::f("%+d", v - d.mid);
	return rack::string::f("%d", v - d.mid);
}
