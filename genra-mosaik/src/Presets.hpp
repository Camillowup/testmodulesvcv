// SPDX-License-Identifier: GPL-3.0-only
// MOSAIK's presets: how the keys play, never which sample. Values in the order of the knobs (Mosaik.cpp, ParamId).
#pragma once
namespace mosaik {
static const int NUM_KNOBS = 12;
struct Preset {
	const char *style, *name, *info;
	//      VARI   TRANSP OCT  SLICE  POLY HOLD   A     D     S     R    TUNE LEVEL
	float v[NUM_KNOBS];
};
static const Preset PRESETS[] = {
    {"HIP-HOP · SOUL", "VOCAL CHOP", "poly · shot", {.50f, 4, 0, .50f, 1, 0, .00f, 1.f, 1.f, .40f, 0, .75f}},
    {"HIP-HOP · SOUL", "MONO CHOP", "mono · shot", {.50f, 4, 0, .60f, 0, 0, .00f, 1.f, 1.f, .30f, 0, .80f}},
    {"HIP-HOP · SOUL", "LONG PHRASES", "mono · shot", {.30f, 3, 0, .05f, 0, 0, .05f, 1.f, 1.f, .45f, 0, .75f}},
    {"HIP-HOP · SOUL", "CHIPMUNK", "poly · shot", {.40f, 12, 1, .45f, 1, 0, .00f, 1.f, 1.f, .40f, 0, .70f}},
    {"HOUSE · GARAGE", "GARAGE VOX", "poly · shot, short", {.80f, 5, 0, .85f, 1, 0, .00f, .55f, 1.f, .30f, 0, .80f}},
    {"HOUSE · GARAGE", "PLUCKED", "poly · hold, no sustain", {.40f, 5, 0, .60f, 1, 1, .00f, .60f, .00f, .55f, 0, .80f}},
    {"HOUSE · GARAGE", "ORGAN HOLD", "poly · hold", {.00f, 5, 0, .40f, 1, 1, .15f, .60f, .90f, .35f, 0, .70f}},
    {"TECHNO · ELECTRO", "TINY BITS", "mono · shot, tiny", {1.f, 7, 0, 1.f, 0, 0, .00f, .40f, 1.f, .20f, 0, .80f}},
    {"TECHNO · ELECTRO", "STAB", "poly · hold, short", {.10f, 7, 0, .60f, 1, 1, .00f, .50f, .15f, .40f, 0, .80f}},
    {"AMBIENT · CHILL", "SLOW PAD", "poly · hold, soft", {.20f, 5, 0, .20f, 1, 1, .72f, .75f, .85f, .85f, 0, .75f}},
    {"AMBIENT · CHILL", "GHOST CHOIR", "poly · hold, high", {.60f, 7, 1, .30f, 1, 1, .65f, .80f, .70f, .90f, 0, .70f}},
    {"AMBIENT · CHILL", "DEEP DRONE", "poly · hold, low", {.10f, 7, -1, .10f, 1, 1, .75f, .80f, 1.f, .90f, 0, .75f}},
};
static const int NUM_PRESETS = sizeof(PRESETS) / sizeof(PRESETS[0]);
} // namespace mosaik
