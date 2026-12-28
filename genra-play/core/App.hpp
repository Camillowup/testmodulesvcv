// SPDX-License-Identifier: GPL-3.0-only
// GENRA PLAY: GENRA CHOP's generator, KISTE and BREAK as a groovebox for the Polyend Play. No platform code (plat.h).
#pragma once
#include "Lib.hpp"
#include "hh/Song.hpp"
#include "SplitterDsp.hpp"
#include <new>

namespace gp {
enum Page { P_MAIN, P_KISTE, P_BREAK, P_KIT, P_SOUND, P_FX, P_SONG, P_SEEDS, P_STEPS, P_SAVE, NUM_PAGES };
enum Key { KEY_A, KEY_B, KEY_L, KEY_PLAY, KEY_R };
enum Btn { B_FILL, B_PATT, B_SAVE, B_COPY, B_VIEW, B_SHIFT };
enum Group { S_KICK, S_SNARE, S_HAT, S_BASS, S_MEL, S_PADS, NUM_GROUPS };
enum Gen { GN_GENRA, GN_EUCLID, GN_MARKOV, GN_LIFE, GN_ARP, GN_CALL, GN_CANON, GN_SHIFT, NUM_GENS };

struct Seed {
	uint16_t seed = 0;
	uint8_t gen = GN_GENRA;
	uint8_t style = 0;
	uint8_t p[8] = {50, 50, 50, 50, 50, 50, 50, 0}; // density, range, four of the generator's own, mutate, rotate
};
struct Slot { // a pattern
	hh::Pattern p;
	uint8_t used, part, num, mute;   // part: hh::Part, 255: none
	int8_t kiste, brk, fx, pad;      // the loop pad, the break, the FX preset (-1: as it is)
	uint16_t kGate, bGate;
	Seed seed[NUM_GROUPS];
	uint64_t lock[NUM_GROUPS];       // steps the seeds leave alone
};
struct SongRow {
	int8_t slot;
	uint8_t bars, fill;
};
struct LoopInfo { // a loop in memory (KISTE)
	Loop l;
	Tempo t;
	int file;                        // -1: empty
	uint32_t from, all;              // the place in the song, its length (frames)
	int8_t key, whole;
	float bpm;
};
struct BrkInfo {
	Loop l;
	int file;                        // -1: made here
	float bpm;
	char name[24];
	uint32_t made;                   // made here: which
	uint8_t kinds[64];
	bool ok;
};
struct SoundPre {
	bool ok;
	uint8_t model;
	gfm::BebenSound b;
	gfm::FunkeSound f;
};
struct FxPre {
	uint8_t ok, color, hall, echo, flags;
	float v[16];
};
struct KitVoiceInfo {
	int file;                        // -1: SPLITTER
	uint32_t seed;
	char name[24];
};
struct Undo {
	Slot s;
	int slot;
	hh::Settings set;
	float bpm, swing;
};

struct Cell { // what a pad is: its light, its name (the map on the screen)
	char t[11];
	uint32_t rgb;
	uint8_t w; // pads wide (the same function), 0: goes on from the left
};

struct App {
	// ---- the platform's side
	void init(Dsp* d, Big* big, int16_t* pool, uint32_t poolSamples, uint32_t seed);
	void poll();
	void pad(int r, int c, bool down);
	void knob(int k, int d);
	void encoder(int d);
	void pushed(bool down);
	void key(int k, bool down);
	void button(int b, bool down);
	void leds(uint8_t rgb[8][20][3]);
	void draw();
	void load(int percent);
	bool dirty;

	Dsp* dsp;
	int16_t* pool;
	uint32_t poolSamples;

	// ---- the song
	static const int SLOTS = 64, ROWS = 32;
	Slot slot[SLOTS], clip;
	bool clipOk;
	int cur;                         // the pattern being played and edited
	hh::Settings set;
	hh::Knobs knobs;
	SongRow row[ROWS];
	int rows, rowSel, form;
	bool songMode, songLoop;
	uint8_t rowLock;                 // LOCK, a bit per Row
	bool lockChords;

	// ---- the screen and the panel
	int page, back, bank;
	bool shift, shiftUsed;
	uint32_t shiftAt;
	bool map;                        // SHIFT held: the pads' names
	char toast[28];
	uint32_t toastAt;
	bool toastOn;
	int voice;                       // KIT: 0..7; STEPS: 0..7 drums, 8 bass 9 melody 10 pads
	int stepSel, group, sound;       // SEEDS' group, SOUND's track 0..2
	bool seedLock;
	int slotSel;                     // SAVE
	int lastKnob;
	uint32_t knobAt;
	int brk;                         // the break chosen
	int cpu, note[3];
	uint32_t now, loadAt;

	// ---- the card
	Lib lib;
	
#ifdef GP_SMALL // (the test on an emulated Cortex-M4, which has less memory)
	static const int KS = 12, KCAP = 88200, BCAP = 176400, KITCAP = 30000;
#else
	static const int KS = 12, KCAP = 705600, BCAP = 352800, KITCAP = 52920; // int16: 8 s stereo, 8 s mono, 1.2 s mono
#endif
	LoopInfo loop[KS];
	int kPad[8], kCur, kPrev[2], kNext; // slots
	bool kReady, kWant;              // the next loop is there; NEXT was pressed before it was
	int kFolder;                     // 0..14, 15: ALL
	int kBars;
	bool kFollow;
	uint32_t kSpot;                  // the place wanted in the song (frames), ~0: any
	int kFile;                       // the file wanted, -1: any
	int browse;                      // the encoder's choice (an index in the kind's list), -1
	float work[7600];
	BrkInfo br[8];
	KitVoiceInfo kitv[NUM_KIT];
	int kitNo;
	int16_t *kMem[KS], *bMem[9], *kitMem[NUM_KIT][KIT_VAR + 1];
	int bFree;                       // the break memory not in use (loading goes there)
	uint8_t kitAlt[NUM_KIT];
	struct Job {
		uint8_t type, a, b;
		int file;
		uint32_t from;
	} job[48];
	int nJobs;
	int jobState;
	uint32_t jobPos, jobLen;
	Wav wav;
	bool cardSeen;

	// ---- sounds
	uint8_t model[3];
	gfm::BebenSound bas;
	gfm::FunkeSound fun[3];
	SoundPre pre[3][8];
	int8_t preSel[3];
	int8_t oct[3];
	FxPre fxp[8];
	int fxSel, hallType, echoType;
	uint8_t latch;                   // FX: HOLD, a bit per DJ pad
	bool holdKey, djUsed;
	Seed kept[16];
	uint8_t keptGroup[16], keptOk[16];
	uint8_t slotUsed[16];            // on the card

	// ---- the panel's state
	int vb;                          // the bar of the pattern in view
	int styleSel;                    // the encoder's choice on MAIN
	bool kmap, pushIs, pushTurned;   // the encoder held: what the knobs do
	uint32_t pushAt;
	int8_t sub[15];
	int ask;                         // SAVE: what wants pressing again
	uint32_t askAt;
	int stepMode, rollLo;            // STEPS: 0 drums 1 bass 2 melody 3 pads; the lowest row
	bool copySeed;
	int sndClipT;
	SoundPre sndClip;
	uint16_t glow[8];                // NEW pads just pressed
	uint32_t glowAt;

	// ---- internals
	hh::Rng rng;
	hh::SampleInfo none;
	hh::PadSet pads[hh::PADS];
	hh::Pattern tmp, tmp2;
	Bar bar[4];
	hh::Render base;                 // the pattern as it sounds (the grid shows it, edits bake it)
	hh::Render mixed;                // (for a break of our own)
	bool stale;
	uint32_t staleAt, seenBars;
	int nextRow, nextBar;            // SONG: what comes after the bar handed over
	int jump;
	Undo un[8];
	int unTop, unN, unKind;
	uint32_t unAt;
	int printTo;
	int16_t* printBuf;
	uint32_t printLen;
	int handNote[2][16];
	uint8_t padDown[8][20];
	char blob[340000];
	splitter::Voice spv;
	splitter::Recipe spr;
	float spPeak, spRaw[KITCAP];
	uint32_t kitDice;
	bool kNoCard;

	// generator
	Slot& S() { return slot[cur]; }
	void pushUndo(int kind);
	void undo();
	void roll(int g, bool say = true);
	void rollGroup(Slot& s, int g);
	void newAll();
	void newRow(int r);
	void setStyle(int st);
	void setKey(int k);
	void applySeed(int g);
	void algo(Slot& s, int g);
	void touch();
	void prepare();
	void prepareSong();
	void bake(int track);
	void cut(LoopInfo& i, int bars);
	void autoSpeed();
	const Loop* kisteNow(const Slot& s) const;
	void kitVariants(int v);
	void editNote(int note);
	float* sndPar(int t, int k, float& lo, float& hi, bool& lg, const char*& name);
	void hold(bool on);
	Bar* spare();
	void fillLoops(Bar& b, const Slot& s);
	void toggle(int r, int st);
	// kiste, break, kit
	void addJob(int type, int a, int b, int file, uint32_t from = 0);
	void doJobs();
	int freeLoop();
	void preload();
	void kisteNext();
	void kisteBack();
	void kisteSpot(uint32_t from);
	void kisteUse(int s);
	void kistePad(int p);
	int pickFile(int kind);
	void loopDone(int s);
	void breakBuiltin(int b, int which);
	void breakDone(int b);
	void setBreak(int b);
	void loadKit(int no);
	int16_t* kitFree(int v) const;
	void kitSet(int v, int var, const Smp& s);
	int kitFile(int v, int skip) const;
	void rndKit();
	void basic(int v);
	const char* kitName(char* b) const;
	int kisteCur() const { return slot[cur].kiste >= 0 && kPad[slot[cur].kiste] >= 0 ? kPad[slot[cur].kiste] : kCur; }
	void setBars(int b);
	void keep(int pad);
	void loadBreak(int b, int file);
	void nextBreak(int d);
	void newSample(int v);
	void stepSample(int v, int d);
	void startPrint();
	void finishPrint();
	// sounds
	void autoSounds();
	void setModel(int t, int m);
	void sendSound(int t);
	void setHall(int h);
	void setEcho(int e);
	void setColor(int c);
	void fxPreset(int i);
	void fxStore(int i);
	// song
	int freeSlot(int from);
	int addPart(int part, bool fresh);
	void makeSong();
	void loadForm(int f);
	void startSong();
	bool save(int i);
	bool loadSong(int i);
	void defaults();
	// panel
	void play(bool on);
	void go(int p);
	void say(const char* fmt, ...) __attribute__((format(printf, 2, 3)));
	void cell(int r, int c, Cell& x);
	/** The knob's name and value; d: turned so far first. */
	void par(int k, int d, char* name, char* val);
	void mutate(int g);
	int groups(int out[6]) const;
	int rollNote(int row) const;
	int noteAt(int t, int st, int note) const;
	void padHit(int r, int c, bool down);
	void pickSlot(int i, bool jumpTo);
	const char* slotName(int i, char* b) const;
	int stepNow() const;
	// drawing
	void head(const char* title, uint32_t rgb, const char* right = nullptr, uint32_t rrgb = 0xffffff);
	void foot(const int* k, int n);
	void drawMap();
	void drawKnobs();
	void dMain(), dKiste(), dBreak(), dKit(), dSound(), dFx(), dSong(), dSeeds(), dSteps(), dSave();
	void wave(int x, int y, int w, int h, const int16_t* d, uint32_t from, uint32_t n, int ch, uint32_t rgb, int bars);
};
uint32_t dim(uint32_t c, float k);
extern const uint32_t ROWC[NUM_ROWS];
} // namespace gp
