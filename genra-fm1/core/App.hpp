// SPDX-License-Identifier: GPL-3.0-only
// GENRA FM: GENRA CHOP's generator with sounds, screen and panel for the M-VAVE FM-1. No platform code in here: a host
// (the browser page in web/, later the FM-1) feeds it knobs, buttons and keys and takes audio, the screen and the LEDs.
#pragma once
#include "Synth.hpp"
#include "hh/Core.hpp"
#include "hh/Song.hpp"
#include "splitter/SplitterDsp.hpp"

namespace gfm {

enum Button { B_FX, B_SEL, B_ENV, B_LFO, B_EDIT, B_GLO, B_HOME, B_SAVE, B_ARP, B_SEQ, B_PLAY, B_REC, B_OCTM, B_OCTP, NUM_BUTTONS };
enum Encoder { E_SELECT, E_PRESETS, E_ALGO, E_K1, E_K2, E_K3, E_K4, NUM_ENC };
enum Page { P_MAIN, P_TRACK, P_STEPS, P_STYLE, P_SONG, P_SOUND, P_FXPAGE, P_SAVEPAGE };
static const int KEYS = 27, W = 240, H = 240, NT = 4, ROWS = 12, SLOTS = 8;

/** Everything SAVE keeps. */
struct Song {
	hh::Pattern pat;
	hh::Settings set;
	hh::Knobs knobs;
	float bpm = 140.f, swing = 0.5f;
	uint32_t seed[NT] = {1, 2, 3, 4};
	uint8_t lock = 0, mute = 0, engine[NT] = {0, 1, 1, 1}, sound[NT][2] = {}, manual = 0; // manual: sounds picked by hand
	float level[NT] = {0.8f, 0.8f, 0.8f, 0.8f}, tone[NT] = {}, decay[NT] = {}, echoSend[NT] = {0.05f, 0.f, 0.5f, 0.25f},
	      revSend[NT] = {0.15f, 0.f, 0.4f, 0.5f};
	float filter = 0.f, echo = 0.25f, reverb = 0.3f, drive = 0.f;
	int echoDiv = 2;
	bool lockChords = false;
	int form = 0, rows = 0;
	int8_t part[ROWS] = {}, bars[ROWS] = {};
	bool songMode = false, songOwn = false;
};
struct Slot {
	uint32_t magic = 0;
	Song s;
};
static const uint32_t SLOT_MAGIC = 0x474d3101u;

struct App {
	App();
	void init(float sampleRate, uint32_t seed);
	// ---- the panel
	void turn(int enc, int steps);
	void button(int b, bool down);
	void key(int k, bool down);
	float master = 0.8f;
	// ---- out
	void render(float* L, float* R); // BLOCK frames
	void draw();
	uint16_t fb[W * H];      // RGB565
	uint8_t led[KEYS + NUM_BUTTONS]; // 0..255: the keys from the left (F3 .. G5), then the buttons
	Slot slot[SLOTS];
	uint32_t slotVersion = 0; // +1 when a slot was written (the host keeps them)

	Song s;
	int page = P_MAIN, sub = 0, track = 1, voice = hh::CH, bar = 0, stepSel = 0, rowSel = 0;
	bool playing = false, rec = false;

	// (public for the tests)
	void newTrack(int t);
	void newAll();
	void undo();
	void setStyle(int style, bool sounds = true);
	void setKey(int k);
	void toggleStep(int step);
	bool save(int i);
	bool load(int i);
	hh::Render base, play; // the pattern as edited; what plays (in SONG: the part's bar)
	int step = -1, songRow = 0, songBar = 0;
	float trackPeak[NT] = {};

private:
	float sr = 44100.f;
	hh::Rng rng;
	hh::SampleInfo none;
	hh::PadSet pads[hh::PADS];
	hh::Pattern tmp, partPat;
	// undo
	static const int UNDOS = 8;
	struct Undo {
		hh::Pattern pat;
		hh::Settings set;
		float bpm, swing;
		uint8_t manual;
	} un[UNDOS];
	int unTop = 0, unN = 0, unKind = -1;
	uint32_t blocks = 0, unAt = 0;
	void pushUndo(int kind);
	// the generator
	void gen(int t);
	void keepLocked(const hh::Pattern& before);
	void autoSounds();
	void loadSound(int t);
	void loadForm(int f);
	void bake(int t);
	bool dirty = true;
	void refresh();
	// playing
	float phase = 0.f;
	int cycle = 0, jumpRow = -1;
	struct Pend {
		int delay;
		int8_t kind, idx, step, sub, subs;
	} pend[128];
	int nPend = 0;
	float period() const { return sr * 15.f / s.bpm; }
	void onStep();
	void prepareBar();
	void schedule(int kind, int idx, int st, float off, int extra);
	void fire(const Pend& p);
	int gate[NT] = {}, sounding[NT][4];
	void noteOn(int t, int n, float vel, bool acc, bool slide);
	void noteOff(int t, int n);
	void trackOff(int t);
	void allOff();
	void hit(int v, float vel);
	// keys held
	int8_t keyNote[KEYS][4];
	int8_t recStep[KEYS];
	uint32_t recAt[KEYS];
	void playKey(int k, bool down);
	// sounds
	splitter::Recipe kit[8];
	uint8_t pic[8][48 * 48];
	int kitTodo = 0;
	float kitKick = 1.f;
	splitter::Voice spl[8], ghost[8];
	Beben beben;
	Funke<4> mel, pad;
	Fx fx;
	float jHeat = 0.f;
	float scope[NT][512];
	int scopeW = 0;
	float hitGlow[8] = {};
	// the panel
	int hold = 0; // blocks NEW is held
	bool newDone = false;
	char toast[24] = "";
	int toastT = 0;
	void say(const char* a, const char* b = "");
	void knob(int k, int d);
	int black(int k) const;
	int white(int k) const;
	// drawing
	void drawMain();
	void drawTrack();
	void drawSteps();
	void drawStyle();
	void drawSong();
	void drawSound();
	void drawFx();
	void drawSave();
	void leds();
};
} // namespace gfm
