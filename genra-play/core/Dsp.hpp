// SPDX-License-Identifier: GPL-3.0-only
// GENRA PLAY: everything that runs in the audio interrupt: the sequencer, the kit, the loops (KISTE, BREAK), the synths,
// the effects. No platform code. The main loop writes `Ctl` and hands over bars and commands; nothing here allocates.
#pragma once
#include "Synth.hpp"
#include "hh/Core.hpp"

namespace gp {
using gfm::BLOCK;
using gfm::clampf;
static const float SR = 44100.f;

// ------------------------------------------------------------------------------------------------ rows and tracks
/** The eight rows of the panel. */
enum Row { R_KICK, R_SNARE, R_HAT, R_BREAK, R_BASS, R_MEL, R_PADS, R_KISTE, NUM_ROWS };
/** The mixer's tracks. */
enum Mix { X_DRUMS, X_BREAK, X_BASS, X_MEL, X_PADS, X_KISTE, NUM_MIX };
/** The kit's voices, in the order of the panel. */
enum KitV { K_KICK, K_SNARE, K_RIM, K_CLAP, K_CH, K_OH, K_TOM, K_PERC, NUM_KIT };
/** hh's drum voice for each of the kit's. */
static const int HH_OF[NUM_KIT] = {hh::KICK, hh::SNARE, hh::RIM, hh::CLAP, hh::CH, hh::OH, hh::TOM, hh::PERC};
static const int KIT_OF[hh::DRUMS] = {K_KICK, K_SNARE, K_CLAP, K_RIM, K_CH, K_OH, K_TOM, K_PERC};
inline int rowOfKit(int k) { return k == K_KICK ? R_KICK : k <= K_CLAP ? R_SNARE : R_HAT; }

// ------------------------------------------------------------------------------------------------ samples
struct Smp { // a one-shot, mono
	const int16_t* d = nullptr;
	uint32_t n = 0;    // frames
	float rate = SR;
};
struct Loop { // a loop, mono or stereo
	const int16_t* d = nullptr;
	uint32_t n = 0;       // frames of the loop (from start)
	uint32_t start = 0;   // frames into d
	uint32_t total = 0;   // frames in d
	uint8_t ch = 1;
	float rate = SR;
	int bars = 2;
};

static const int KIT_VAR = 4; // RANDOM swaps between so many loaded samples
struct KitPar {
	Smp s[KIT_VAR];
	int have = 0;
	float level = 0.8f, tune = 0.f, decay = 1.f, start = 0.f, drive = 0.f, bits = 0.f, cut = 1.f, pan = 0.f, random = 0.f, chance = 0.f;
	int repType = 0, repGrid = 2;
	bool mute = false, solo = false;
};

// ------------------------------------------------------------------------------------------------ what the main loop sets
enum Gest { G_REVERSE, G_HALF, G_GATE, G_LOOP, G_TAPE, G_LP, G_HP, G_TUNE, NUM_GEST };
enum Repeat { RP_STRAIGHT, RP_TRIPLET, RP_FASTER, RP_SLOWER, RP_FADE, RP_UP, RP_DOWN, RP_PAN, NUM_REP };
enum Rearr { RA_MIRROR, RA_BOUNCE, RA_HALVES, RA_THREES, RA_SNARES, RA_KICKS, RA_SKIP, RA_SCATTER, NUM_RA };
enum Dj { DJ_ECHO, DJ_ST4, DJ_ST8, DJ_ST16, DJ_TAPE, DJ_SPIN, DJ_LOW, DJ_HIGH, NUM_DJ };
enum Color { C_OFF, C_VINYL, C_TAPE, C_LOFI, C_DRIVE, C_CHORUS, C_PHASER, C_ISO, NUM_COLOR };

struct Ctl {
	float bpm = 90.f, swing = 0.5f, master = 0.8f;
	uint8_t mute = 0;          // a bit per Row
	float level[NUM_MIX] = {0.8f, 0.7f, 0.8f, 0.7f, 0.6f, 0.7f};
	float hall[NUM_MIX] = {0.10f, 0.05f, 0.f, 0.35f, 0.45f, 0.10f};
	float echo[NUM_MIX] = {0.f, 0.f, 0.f, 0.30f, 0.10f, 0.f};
	float duck[NUM_MIX] = {};  // by the kick
	uint8_t chorus = 0, lofi = 0; // a bit per Mix (bass, melody, pads)
	bool replace = false;      // the break instead of the kit
	// KISTE
	float kFilter = 0.f, kLow = 1.f, kMid = 1.f, kHigh = 1.f, kDrive = 0.f, kVinyl = 0.f, kPitch = 0.f, kSpeed = 1.f, kOffset = 0.f;
	uint8_t kKill = 0;         // bits low, mid, high
	bool kRev = false, kSlice = false;
	// BREAK
	float bPitch = 0.f, bDecay = 1.f, bStutter = 0.f, bShuffle = 0.f, bCut = 0.f, bMorph = 0.f, bPunch = 0.f, bFilter = 0.f, bDrive = 0.f, bA = 0.f, bB = 1.f;
	uint32_t bSeed = 1;
	float bRate = 1.f;         // steps
	int8_t bRearr = -1, bRepeat = -1; // held or latched
	uint8_t bGest = 0;         // bits
	bool bRoll = false, bVary = false, bRevPat = false;
	uint8_t bKind[64] = {};    // each 16th of the break: 1 kick 2 snare 4 hat (of the slot playing)
	// FX
	uint8_t dj = 0;            // bits
	int8_t apply = -1;         // a Mix or -1: all
	bool kickDry = false;
	int color = C_OFF;
	float colorAmt = 0.5f, djFilter = 0.f, width = 0.5f;
	float hallAmt = 0.5f, hallSize = 0.55f, hallDamp = 0.4f, hallPre = 0.1f, hallDuck = 0.f, hallFb = 0.7f;
	bool freeze = false, hallOn = true, echoOn = true, pingpong = true, echoTape = false;
	float echoSteps = 3.f, echoAmt = 0.5f, echoFb = 0.45f, echoTone = 0.5f, echoWow = 0.2f, echoDuck = 0.f;
	int voiceCap = 4;          // less when the processor has too much to do
};

/** A bar (or the four of a pattern) ready to play. */
struct Bar {
	hh::Render r;
	int off = 0;               // where in r the bar starts (the song plays one bar at a time)
	uint8_t mute = 0;          // the part's own mutes, a bit per Row
	uint16_t kGate = 0xffff, bGate = 0xffff;
	Loop kiste, brk, brk2;     // d == nullptr: none
	int row = 0, bar = 0;      // for the display
	int kisteStep = 0;         // where the loops are: 16ths since the row began
};

enum CmdT { CM_HIT, CM_NOTE, CM_OFF, CM_CHOP, CM_PLAY, CM_STOP, CM_KISTE, CM_KSTOP };
struct Cmd {
	uint8_t t = 0, a = 0;
	int8_t b = 0;
	float v = 0.f;
};

// ------------------------------------------------------------------------------------------------ the players
struct KitVoice {
	const int16_t* d = nullptr;
	uint32_t n = 0, i = 0, f = 0, inc = 0;
	float g = 0.f, gk = 1.f, gl = 0.7f, gr = 0.7f, z = 0.f, lpk = 1.f, drv = 0.f, hold = 0.f, cut = 0.f;
	int bits = 0, hc = 0;
};

/** One reading head of a loop. */
struct Head {
	int64_t p = 0; // 48.16
	int32_t inc = 65536;
	int32_t left = 0; // output samples until it fades
	float g = 0.f, dg = 0.f, amp = 1.f, ampK = 1.f;
};
struct LoopPlayer {
	Loop l;
	Head h[2];
	int cur = 0;
	bool on = false;
	void stop();
	/** Go to `src` (source frames into the loop), at `inc`; glue: carry on if it is there already. */
	void go(float src, float speed, int len, bool glue, float decay = 1.f);
	void render(float* L, float* R);
};

struct Stereo2 { // a state variable filter for two sides
	float a[2] = {}, b[2] = {}, g = 0.1f, k = 1.f, h = 1.f;
	void set(float fc, float q);
	void run(int c, float x, float& lp, float& hp) {
		float y = (x - (g + k) * a[c] - b[c]) * h, bp = g * y + a[c];
		a[c] = g * y + bp;
		lp = g * bp + b[c];
		b[c] = g * bp + lp;
		hp = y;
	}
};

struct Big { // the long lines (SDRAM)
	static const int E = 65536, DJN = 131072;
	int16_t echo[2][E];
	int16_t dj[2][DJN];
	int16_t pre[8192];
	int16_t cho[2][2048];
};

struct Dsp {
	Ctl c;
	KitPar kit[NUM_KIT];
	Big* big = nullptr;
	// ---- the handing over (main loop -> interrupt)
	Bar* volatile cur = nullptr;
	Bar* volatile next = nullptr;   // taken at the next step (pattern) or bar (song)
	volatile bool nextAtBar = false;
	volatile uint32_t barsTaken = 0;
	Cmd cmd[32];
	volatile uint8_t cmdW = 0, cmdR = 0;
	bool push(int t, int a = 0, int b = 0, float v = 0.f);
	// ---- the display reads these
	volatile bool playing = false;
	volatile int step = -1;         // 0..63 in the pattern
	volatile int loopStep = 0;      // 16ths since the loops began
	volatile int brkStep = 0;       // the 16th of the break that sounds
	float peak[NUM_MIX] = {};
	uint8_t kitGlow[NUM_KIT] = {};
	volatile float kPos = 0.f;      // 0..1 in KISTE's loop
	// PRINT: the break, recorded
	int16_t* volatile rec = nullptr;
	volatile uint32_t recN = 0, recLen = 0;
	volatile bool recArm = false;   // it begins with the next bar

	gfm::Beben beben;
	gfm::Funke<1> pluck;            // UPRIGHT and E-BASS
	bool bassPluck = false;
	gfm::Funke<3> mel;
	gfm::Funke<4> pad;

	void init(Big* b);
	void render(float* L, float* R); // BLOCK frames
	float period() const { return SR * 15.f / c.bpm; }

private:
	// the sequencer
	float phase = 0.f;
	int cycle = 0;
	hh::Rng rng;
	struct Pend {
		int delay;
		uint8_t kind, idx, acc, slide;
		int8_t pitch[4];
		float vel, len;
	} pend[96];
	int nPend = 0;
	int gate[3] = {};
	int8_t snd[3][4];
	bool held(int row) const;
	void onStep();
	void drumsAt(const Bar& b, int st, int extra, bool neg);
	void queue(int kind, int idx, float off, int extra, const int8_t* p, int np, float vel, float len, int subs, bool acc, bool slide, float ch, int cond, int st);
	void fire(const Pend& p);
	void trackOff(int t);
	void hit(int k, float vel);
	void kisteStep(const Bar& b, bool barStart);
	void breakStep(const Bar& b, bool force);
	void doCmd(const Cmd& m);
	// the voices
	KitVoice kv[NUM_KIT], ghost[NUM_KIT];
	LoopPlayer kp, bp, bp2;
	int kInStep = 0;
	int scat[8] = {0, 1, 2, 3, 4, 5, 6, 7};
	int brkCnt = 0, repN = 0, repFrom = -1, loopFrom = -1;
	float repT = 0.f, repLen = 0.f, tapeV = 1.f, tuneAmt = 0.f, lpAmt = 0.f, hpAmt = 0.f, repPan = 0.f, gateT = 0.f, gateG = 1.f;
	bool wasRep = false;
	float duckEnv = 0.f;
	gfm::Rand noise;
	// the filters
	Stereo2 kLo, kHi, kDj, bLp, bHp, bDj, mDj, dLo, dHi, isoL, isoH;
	void kisteFx(float* L, float* R);
	void breakFx(float* L, float* R);
	// the effects
	int16_t rv[4][2048];
	float hz_[2] = {};
	int loopTail = 0;
	int rw = 0, ew = 0, pw = 0, cw = 0;
	float rz[4] = {}, eT = 0.f, ez[2] = {}, eh[2] = {}, wow = 0.f, lfo = 0.f;
	// the DJ pads
	int dw = 0;
	uint8_t djWas = 0;
	int djFrom[NUM_DJ] = {}, djT[NUM_DJ] = {};
	float djMix[NUM_DJ] = {}, djPos[NUM_DJ] = {}, lowAmt = 0.f, highAmt = 0.f;
	void dj(float* L, float* R, float* toEcho);
	// the colour
	float ap[2][4] = {}, chold[2] = {}, cz[2] = {}, crackle = 0.f;
	int chc = 0;
	void color(float* L, float* R);
	float lim = 0.f, lofiH[NUM_MIX] = {}, sm[NUM_MIX] = {};
	int lofiC = 0;
	float muteG[NUM_ROWS] = {1, 1, 1, 1, 1, 1, 1, 1};
};
} // namespace gp
