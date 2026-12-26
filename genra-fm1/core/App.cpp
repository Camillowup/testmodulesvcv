// SPDX-License-Identifier: GPL-3.0-only
#include "App.hpp"
#include "Font.h"
#include "jcore.h"
#include <cstdio>
#include <cstring>

namespace gfm {
using namespace hh;

static const char* const TRK[NT] = {"DRUMS", "BASS", "MELODY", "PADS"};
static const char* const TRK4[NT] = {"DRUM", "BASS", "MELO", "PADS"};
static const char* const DIVS[] = {"1/16", "1/8", "1/8D", "1/4"};
static const float DIV_STEPS[] = {1.f, 2.f, 3.f, 4.f};
static const int WHITE_OF[KEYS] = {0, -1, 1, -1, 2, -1, 3, 4, -1, 5, -1, 6, 7, -1, 8, -1, 9, -1, 10, 11, -1, 12, -1, 13, 14, -1, 15};
static const int BLACK_OF[KEYS] = {-1, 0, -1, 1, -1, 2, -1, -1, 3, -1, 4, -1, -1, 5, -1, 6, -1, 7, -1, -1, 8, -1, 9, -1, -1, 10, -1};
int App::white(int k) const { return WHITE_OF[k]; }
int App::black(int k) const { return BLACK_OF[k]; }

// SPLITTER's sets for GENRA FM: picked from its factory presets (CHOP's and TECHNO's)
struct SplSet {
	const char* name;
	uint32_t seed;
	bool free;
	float kick; // times the kick's decay
};
static const SplSet SETS[] = {
    {"DUSTY BOOM BAP", 170, false, 1.f}, {"PAPER SNARE", 226, false, 1.f},   {"BASEMENT KIT", 240, false, 1.2f}, {"CRATE DIGGER", 254, false, 1.f},
    {"TAPE HISS", 702, false, 1.f},      {"COLD COFFEE", 828, false, 1.f},   {"808 SLIDE", 29619, false, 2.4f},  {"ICE CHAIN", 32468, false, 2.f},
    {"WAREHOUSE", 149, false, 1.f},      {"STEEL FLOOR", 156, false, 1.f},   {"CLICK HOUSE", 198, false, 0.8f},  {"RUST", 380, false, 1.f},
    {"ELECTRO BREAK", 114, false, 1.f},  {"SPACE FUNK", 1752, false, 1.f},   {"BROKEN ROBOT", 4711, true, 1.f},
};
static const int NUM_SETS = sizeof SETS / sizeof *SETS;
static const int LANE[8] = {0, 1, 2, 6, 3, 4, 5, 7}; // GENRA's drum voices on DRUM-X's lanes

static int numSounds(int t, int e) {
	if (t == T_DRUMS)
		return e ? jc_nkits() : NUM_SETS;
	return !e ? jc_npresets() : t == T_BASS ? NUM_BEBEN : NUM_FUNKE;
}
static const char* soundName(int t, int e, int i) {
	if (t == T_DRUMS)
		return e ? jc_kit_name(i) : SETS[i % NUM_SETS].name;
	return !e ? jc_preset_name(i) : t == T_BASS ? BEBENS[i % NUM_BEBEN].name : FUNKES[i % NUM_FUNKE].name;
}
static const char* engineName(int t, int e) {
	if (t == T_DRUMS)
		return e ? "DRUM-X" : "SPLITTER";
	return !e ? "FM6" : t == T_BASS ? "BEBEN" : "FUNKE";
}
static int wrapi(int v, int n) { return ((v % n) + n) % n; }
static int clampi(int v, int a, int b) { return v < a ? a : v > b ? b : v; }

App::App() {
	for (auto& a : keyNote)
		for (int8_t& n : a)
			n = -1;
	for (auto& a : sounding)
		for (int& n : a)
			n = -1;
	memset(scope, 0, sizeof scope);
	memset(pic, 0, sizeof pic);
	memset(recStep, -1, sizeof recStep);
	memset(led, 0, sizeof led);
	memset(fb, 0, sizeof fb);
	fx.clear();
}

void App::init(float sampleRate, uint32_t seed) {
	sr = sampleRate;
	rng.seed(seed * 2654435761u + 77u);
	jc_init();
	beben.sr = mel.sr = pad.sr = fx.sr = sr;
	beben.dt = mel.dt = pad.dt = BLOCK / sr;
	s.set.key.root = 9, s.set.key.minor = true, s.set.keyAuto = false;
	s.knobs.dens[T_DRUMS] = 0.6f;
	setStyle(18);
	unN = 0, toastT = 0;
	refresh();
}

void App::say(const char* a, const char* b) {
	snprintf(toast, sizeof toast, "%s%s%s", a, *b ? " " : "", b);
	toastT = (int) (1.1f * sr / BLOCK);
}

// ------------------------------------------------------------------------------------------------ the generator
void App::pushUndo(int kind) {
	// turning a knob is one step to undo, not fifty
	if (kind >= 0 && kind == unKind && blocks - unAt < (uint32_t) (1.2f * sr / BLOCK)) {
		unAt = blocks;
		return;
	}
	unKind = kind, unAt = blocks;
	Undo& u = un[unTop];
	u.pat = s.pat, u.set = s.set, u.bpm = s.bpm, u.swing = s.swing, u.manual = s.manual;
	unTop = (unTop + 1) % UNDOS;
	unN = unN < UNDOS ? unN + 1 : UNDOS;
}
void App::undo() {
	if (!unN) {
		say("NO MORE UNDO");
		return;
	}
	unTop = (unTop + UNDOS - 1) % UNDOS, unN--;
	const Undo& u = un[unTop];
	bool st = u.set.style != s.set.style;
	s.pat = u.pat, s.set = u.set, s.bpm = u.bpm, s.swing = u.swing, s.manual = u.manual;
	if (st)
		autoSounds();
	unKind = -1, dirty = true;
	say("UNDO");
}
void App::gen(int t) { generate(s.pat, t, s.set, none, pads, s.seed[t < 0 || t >= NT ? 0 : t], s.lockChords, s.bpm); dirty = true; }
void App::keepLocked(const Pattern& b) {
	if (s.lock & 1)
		memcpy(s.pat.drum, b.drum, sizeof b.drum);
	if (s.lock & 2)
		memcpy(s.pat.bass, b.bass, sizeof b.bass);
	if (s.lock & 4)
		memcpy(s.pat.mel, b.mel, sizeof b.mel);
	if (s.lock & 8)
		memcpy(s.pat.pad, b.pad, sizeof b.pad);
	for (int t = 0; t < NT; t++)
		if (s.lock >> t & 1)
			s.pat.edited[t] = b.edited[t];
}
void App::newTrack(int t) {
	pushUndo(-1);
	s.seed[t] = rng.next();
	if (t == T_MEL)
		s.set.motivSeed = rng.next() | 1u;
	gen(t);
	say("NEW", TRK[t]);
}
void App::newAll() {
	pushUndo(-1);
	tmp = s.pat;
	for (uint32_t& x : s.seed)
		x = rng.next();
	if (!(s.lock & 4))
		s.set.motivSeed = rng.next() | 1u;
	gen(-1);
	keepLocked(tmp);
	say("NEW ALL");
}
void App::setStyle(int style, bool sounds) {
	pushUndo(100);
	s.set.style = wrapi(style, NUM_STYLES);
	const Style& st = STYLES[s.set.style];
	s.set.bassMode = st.bass == BM_808 ? 3 : st.bass == BM_WALK ? 2 : 0;
	s.set.padMode = st.pad;
	s.set.drumMode = 0;
	s.bpm = st.bpm, s.swing = st.swing;
	tmp = s.pat;
	for (uint32_t& x : s.seed)
		x = rng.next();
	if (!(s.lock & 4))
		s.set.motivSeed = rng.next() | 1u;
	gen(-1);
	keepLocked(tmp);
	if (sounds)
		autoSounds();
	if (!s.songOwn)
		loadForm(autoForm(s.set.style));
}
/** The key: the notes move with it (nearest way); from minor to major the free tracks are made again. */
void App::setKey(int k) {
	pushUndo(101);
	k = wrapi(k, 24);
	int root = k % 12;
	bool minor = k < 12;
	int d = wrapi(root - s.set.key.root, 12);
	if (d > 6)
		d -= 12;
	bool turn = minor != s.set.key.minor;
	s.set.key.root = root, s.set.key.minor = minor;
	auto mv = [&](int8_t& n) {
		if (n >= 0)
			n = (int8_t) clampi(n + d, 0, 127);
	};
	for (int i = 0; i < LEN; i++) {
		mv(s.pat.bass[i].pitch), mv(s.pat.mel[i].pitch);
		for (int8_t& n : s.pat.pad[i].pitch)
			mv(n);
	}
	for (Chord& c : s.pat.bar)
		c.root = wrapi(c.root + d, 12);
	// a line that has wandered comes back into its range
	auto fold = [](Note* l, int lo, int hi) {
		int sum = 0, n = 0;
		for (int i = 0; i < LEN; i++)
			if (l[i].pitch >= 0)
				sum += l[i].pitch, n++;
		int o = n && sum / n < lo ? 12 : n && sum / n > hi ? -12 : 0;
		for (int i = 0; i < LEN && o; i++)
			if (l[i].pitch >= 0)
				l[i].pitch = (int8_t) (l[i].pitch + o);
	};
	fold(s.pat.bass, 30, 48), fold(s.pat.mel, 60, 82);
	if (turn) {
		tmp = s.pat;
		generate(s.pat, T_HARMONY, s.set, none, pads, s.seed[1], false, s.bpm);
		keepLocked(tmp);
	}
	dirty = true;
}
/** The sounds that fit the style (a track whose sound was picked by hand keeps it). */
void App::autoSounds() {
	const Style& st = STYLES[s.set.style];
	auto is = [&](const char* w) { return strstr(st.name, w) != nullptr; };
	int a[NT][2] = {};
	bool techno = st.era == E_TECHNO;
	// drums {SPLITTER, DRUM-X}
	int d0 = 0, d1 = 0;
	if (is("Schranz") || is("Industrial") || is("Hard"))
		d0 = 11, d1 = 4;
	else if (is("Bass") || is("Break") || is("Jungle") || is("Neuro") || is("Halftime") || is("Drill 'n"))
		d0 = 12, d1 = 8;
	else if (is("Minimal") || is("House") || is("Garage") || is("2-Step"))
		d0 = 10, d1 = 1;
	else if (is("Dub"))
		d0 = 9, d1 = 6;
	else if (techno)
		d0 = 8, d1 = 7;
	else if (is("Lo-Fi") || is("Dilla") || is("Abstract") || is("Drumless") || is("Trip"))
		d0 = 4, d1 = 3;
	else if (trapStyle(s.set.style))
		d0 = 6, d1 = 2;
	else if (st.era == E_80)
		d0 = 13, d1 = 2;
	else if (is("Jazz") || is("Soul"))
		d0 = 5, d1 = 5;
	else if (is("Dark") || is("Grimy"))
		d0 = 2, d1 = 0;
	a[0][0] = d0, a[0][1] = d1;
	// bass {FM6, BEBEN}
	int b = 3, f = 2;
	switch (st.bass) {
		case BM_808: case BM_DRILL: b = 0, f = 2; break;
		case BM_WALK: case BM_SUB: b = 2, f = 2; break;
		case BM_FUNK: case BM_OCTAVE: b = 4, f = 13; break;
		default: break;
	}
	if (is("Acid"))
		b = 6, f = 13;
	else if (is("Dubstep"))
		b = 8, f = 13;
	else if (is("Riddim") || is("Neuro"))
		b = 7, f = 13;
	else if (is("Drum & Bass") || is("Jungle") || is("Bassline"))
		b = 5, f = 13;
	a[1][0] = f, a[1][1] = b;
	static const int MF[] = {0, 3, 1, 9, 7}, MS[] = {0, 7, 3, 1, 5}; // STAB LEAD BELL JAZZ RIFF
	a[2][0] = MF[clampi(st.mel, 0, 4)], a[2][1] = MS[clampi(st.mel, 0, 4)];
	if (techno && st.mel == MM_STAB)
		a[2][0] = 10, a[2][1] = 13;
	static const int PF[] = {4, 0, 12}, PS[] = {9, 1, 10}; // SUSTAIN STAB SWELL
	a[3][0] = PF[clampi(st.pad, 0, 2)], a[3][1] = PS[clampi(st.pad, 0, 2)];
	for (int t = 0; t < NT; t++)
		if (!(s.manual >> t & 1)) {
			s.sound[t][0] = (uint8_t) a[t][0], s.sound[t][1] = (uint8_t) a[t][1];
			loadSound(t);
		}
}
void App::loadSound(int t) {
	int e = s.engine[t], i = s.sound[t][e];
	float dec = std::exp2(s.decay[t] * 2.f);
	trackOff(t);
	if (t == T_DRUMS) {
		if (e) {
			jc_kit(i);
			jc_drum((int) (s.tone[0] * 40.f), (int) (s.decay[0] * 50.f), 0);
		} else
			kitTodo = 8;
	} else if (!e) {
		jc_preset(t, i);
		// (FM6: its own envelopes; TONE is the modulation, DECAY the release)
		static const int8_t MOD[] = {0, 0, 0, 0, 0, 0, 0, 0, -20, 12, 20, -25, -10, 25, -15};
		jc_fm(t, (i < 15 ? MOD[i] : 0) + (int) (s.tone[t] * 40.f), clampi((int) (s.decay[t] * 60.f), 0, 100), t == T_BASS ? 20 : 0);
	} else if (t == T_BASS)
		beben.sound = i, beben.tone = 2.5f * s.tone[t], beben.decay = dec;
	else {
		Funke<4>& u = t == T_MEL ? mel : pad;
		u.sound = i, u.tone = 2.5f * s.tone[t], u.decay = dec;
	}
}
void App::loadForm(int f) {
	s.form = wrapi(f, NUM_FORMS);
	const SongForm& F = FORMS[s.form];
	s.rows = F.n < ROWS ? F.n : ROWS;
	for (int i = 0; i < s.rows; i++)
		s.part[i] = (int8_t) F.part[i], s.bars[i] = (int8_t) F.bars[i];
	rowSel = 0;
	if (songRow >= s.rows)
		songRow = songBar = 0;
}
void App::refresh() {
	if (!dirty)
		return;
	dirty = false;
	hh::render(s.pat, s.knobs, base);
	if (!s.songMode || !playing)
		play = base;
}
/** Edits by hand: what the knobs made of the track becomes its notes (as CHOP GRID does it). */
void App::bake(int t) {
	refresh();
	if (s.pat.edited[t])
		return;
	switch (t) {
		case T_DRUMS:
			for (int v = 0; v < DRUMS; v++)
				for (int i = 0; i < LEN; i++)
					s.pat.drum[v][i] = base.drum[v][i], s.pat.drum[v][i].prio = 0.f;
			break;
		case T_BASS:
			for (int i = 0; i < LEN; i++) {
				s.pat.bass[i] = base.bass[i], s.pat.bass[i].prio = 0.f;
				if (s.pat.bass[i].pitch >= 0)
					s.pat.bass[i].pitch = (int8_t) clampi(s.pat.bass[i].pitch - 12 * s.knobs.bassOct, 0, 127);
			}
			break;
		case T_MEL:
			for (int i = 0; i < LEN; i++)
				s.pat.mel[i] = base.mel[i], s.pat.mel[i].prio = 0.f;
			break;
		default:
			for (int i = 0; i < LEN; i++)
				s.pat.pad[i] = base.pad[i], s.pat.pad[i].prio = 0.f;
			break;
	}
	s.knobs.cut[t] = 0.f;
	s.pat.edited[t] = true;
}
void App::toggleStep(int st) {
	pushUndo(110 + track);
	bake(track);
	int i = bar * STEPS + st;
	stepSel = i;
	const Chord& c = s.pat.bar[bar];
	int root = c.valid() ? c.root : s.set.key.root;
	if (track == T_DRUMS) {
		Hit& h = s.pat.drum[voice][i];
		if (h.vel > 0.f)
			h = Hit();
		else {
			h = Hit(), h.vel = 0.8f;
			if (!playing)
				hit(voice, 0.8f);
		}
	} else if (track < T_PAD) {
		Note* l = track == T_BASS ? s.pat.bass : s.pat.mel;
		if (l[i].pitch >= 0)
			l[i] = Note();
		else {
			// the pitch of the note before, moved onto this bar's chord when there is none
			int p = -1;
			for (int k = i - 1; k >= bar * STEPS && p < 0; k--)
				p = l[k].pitch;
			if (p < 0)
				p = (track == T_BASS ? 36 : 60) + root - (track == T_BASS && root > 7 ? 12 : 0);
			l[i] = Note(), l[i].pitch = (int8_t) p, l[i].len = track == T_BASS ? 2.f : 1.f;
		}
	} else {
		PadEv& e = s.pat.pad[i];
		if (e.pitch[0] >= 0)
			e = PadEv();
		else {
			int tones[5], n = c.valid() ? tonesOf(c, tones) : 0;
			e = PadEv(), e.len = 4.f;
			for (int k = 0; k < PAD_VOICES && k < n; k++)
				e.pitch[k] = (int8_t) (54 + wrapi(tones[k] - 54, 12));
			if (!n)
				e.pitch[0] = (int8_t) (60 + root);
		}
	}
	dirty = true;
}
bool App::save(int i) {
	Slot& sl = slot[i];
	sl.magic = SLOT_MAGIC, sl.s = s, sl.s.set.hirn = nullptr;
	slotVersion++;
	char b[4] = {(char) ('1' + i), 0};
	say("SAVED", b);
	return true;
}
bool App::load(int i) {
	if (slot[i].magic != SLOT_MAGIC) {
		say("EMPTY SLOT");
		return false;
	}
	pushUndo(-1);
	allOff();
	s = slot[i].s;
	s.set.hirn = nullptr;
	s.set.style = clampi(s.set.style, 0, NUM_STYLES - 1);
	for (int t = 0; t < NT; t++) {
		s.engine[t] &= 1;
		for (int e = 0; e < 2; e++)
			s.sound[t][e] = (uint8_t) clampi(s.sound[t][e], 0, numSounds(t, e) - 1);
		loadSound(t);
	}
	s.rows = clampi(s.rows, 1, ROWS);
	songRow = songBar = rowSel = 0;
	dirty = true;
	char b[4] = {(char) ('1' + i), 0};
	say("LOADED", b);
	return true;
}

// ------------------------------------------------------------------------------------------------ notes
void App::hit(int v, float vel) {
	hitGlow[v] = 1.f;
	if (s.engine[0]) {
		jHeat = 6.f;
		jc_hit(LANE[v], clampi((int) (vel * 127.f), 1, 127));
		return;
	}
	if (spl[v].active)
		ghost[v] = spl[v], ghost[v].release(3.f);
	if (v == CH && spl[OH].active)
		spl[OH].release(6.f);
	splitter::Mods m;
	m.tune = 12.f * s.tone[0];
	m.decay = std::exp2(s.decay[0] * 2.f) * (v == KICK ? kitKick : 1.f);
	spl[v].start(kit[v], m, vel, sr);
}
void App::noteOn(int t, int n, float vel, bool acc, bool slide) {
	if (!s.engine[t]) {
		jHeat = 6.f;
		jc_on(t, n, clampi((int) ((0.35f + 0.65f * vel) * 115.f) + (acc ? 12 : 0), 1, 127));
	} else if (t == T_BASS)
		beben.on(n, vel, acc, slide);
	else
		(t == T_MEL ? mel : pad).on(n, vel, slide && t == T_MEL);
}
void App::noteOff(int t, int n) {
	if (!s.engine[t])
		jc_off(t, n);
	else if (t == T_BASS)
		beben.off(n);
	else
		(t == T_MEL ? mel : pad).off(n);
}
void App::trackOff(int t) {
	if (t == T_DRUMS)
		return;
	for (int& n : sounding[t]) {
		if (n >= 0)
			jc_off(t, n);
		n = -1;
	}
	if (t == T_BASS)
		beben.off(-1);
	else
		(t == T_MEL ? mel : pad).off(-1);
	gate[t] = 0;
}
void App::allOff() {
	for (int t = 0; t < NT; t++)
		trackOff(t);
	jc_alloff();
	nPend = 0;
}

// ------------------------------------------------------------------------------------------------ the sequencer
void App::prepareBar() {
	if (!s.songMode) {
		refresh();
		play = base;
		return;
	}
	int part = s.part[songRow];
	int next = songRow + 1 < s.rows ? s.part[songRow + 1] : -1;
	uint32_t seed = (uint32_t) (songRow * 131 + 17) ^ s.seed[0];
	// the same notes, the part shapes them (as MAKE SONG in GENRA CHOP)
	makePart(partPat, s.pat, part, 0, s.set, none, pads, seed, s.bpm);
	shapeBar(partPat, part, songBar, s.bars[songRow], true, next, s.set.style, seed + (uint32_t) songBar);
	hh::render(partPat, s.knobs, play);
}
void App::schedule(int kind, int idx, int st, float off, int extra) {
	float ch = 1.f;
	int cond = 0, subs = 1;
	switch (kind) {
		case 0: ch = play.drum[idx][st].chance, cond = play.drum[idx][st].cond, subs = play.drum[idx][st].ratchet; break;
		case 1: ch = play.bass[st].chance, cond = play.bass[st].cond; break;
		case 2: ch = play.mel[st].chance, cond = play.mel[st].cond; break;
		default: ch = play.pad[st].chance, cond = play.pad[st].cond; break;
	}
	if ((cond == 1 && !(cycle & 1)) || (ch < 1.f && rng.uni() >= ch))
		return;
	float P = period(), sw = st & 1 ? 2.f * s.swing - 1.f : 0.f;
	int d = extra + (int) ((sw + off) * P);
	subs = clampi(subs, 1, 8);
	for (int k = 0; k < subs && nPend < 128; k++)
		pend[nPend++] = {(d < 0 ? 0 : d) + (int) (k * P / subs), (int8_t) kind, (int8_t) idx, (int8_t) st, (int8_t) k, (int8_t) subs};
}
void App::onStep() {
	if (step < 0) { // PLAY
		step = 0;
		if (s.songMode)
			songBar = 0;
		prepareBar();
	} else {
		step = (step + 1) % LEN;
		if (!step)
			cycle++;
		if (step % STEPS == 0) {
			if (s.songMode) {
				if (jumpRow >= 0)
					songRow = jumpRow, songBar = 0, jumpRow = -1;
				else if (++songBar >= s.bars[songRow])
					songBar = 0, songRow = (songRow + 1) % s.rows;
				step = (songBar % BARS) * STEPS;
			}
			prepareBar();
		} else if (!s.songMode && dirty)
			refresh();
	}
	bool barStart = step % STEPS == 0, barEnd = step % STEPS == STEPS - 1;
	int nx = (step + 1) % LEN, P = (int) period();
	auto q = [&](int kind, int idx, auto on, auto off) {
		if (on(step) && (off(step) >= 0.f || (s.songMode && barStart)))
			schedule(kind, idx, step, off(step) > 0.f ? off(step) : 0.f, 0);
		if (on(nx) && off(nx) < 0.f && !(s.songMode && barEnd))
			schedule(kind, idx, nx, off(nx), P);
	};
	for (int v = 0; v < DRUMS; v++)
		q(0, v, [&](int i) { return play.drum[v][i].vel > 0.f; }, [&](int i) { return play.drum[v][i].off; });
	q(1, 0, [&](int i) { return play.bass[i].pitch >= 0; }, [&](int i) { return play.bass[i].off; });
	q(2, 0, [&](int i) { return play.mel[i].pitch >= 0; }, [&](int i) { return play.mel[i].off; });
	q(3, 0, [&](int i) { return play.pad[i].pitch[0] >= 0; }, [&](int i) { return play.pad[i].off; });
}
void App::fire(const Pend& p) {
	int t = p.kind;
	if (s.mute >> t & 1)
		return;
	float P = period();
	if (t == T_DRUMS) {
		const Hit& h = play.drum[p.idx][p.step];
		if (h.vel > 0.f)
			hit(p.idx, h.vel * (1.f - 0.12f * (p.subs - 1 - p.sub)));
		return;
	}
	auto stop = [&]() {
		for (int& n : sounding[t]) {
			if (n >= 0)
				noteOff(t, n);
			n = -1;
		}
	};
	if (t == T_PAD) {
		const PadEv& e = play.pad[p.step];
		if (e.pitch[0] < 0)
			return;
		stop();
		for (int k = 0; k < PAD_VOICES; k++)
			if (e.pitch[k] >= 0)
				noteOn(t, sounding[t][k] = e.pitch[k], e.vel, false, false);
		gate[t] = (int) (e.len * P) - 88;
		return;
	}
	const Note& n = (t == T_BASS ? play.bass : play.mel)[p.step];
	if (n.pitch < 0)
		return;
	int old = sounding[t][0];
	if (n.slide && old >= 0 && old != n.pitch) { // legato: the new note first, then the old one goes
		noteOn(t, n.pitch, n.vel, n.acc, true);
		if (!s.engine[t])
			noteOff(t, old);
	} else {
		stop();
		noteOn(t, n.pitch, n.vel, n.acc, n.slide);
	}
	sounding[t][0] = n.pitch;
	// a note that is slid out of rings into the next one
	int nx = p.step + (int) (n.len + 0.5f);
	bool tie = nx < LEN && (t == T_BASS ? play.bass : play.mel)[nx].pitch >= 0 && (t == T_BASS ? play.bass : play.mel)[nx].slide;
	gate[t] = (int) (n.len * P) + (tie ? (int) (0.5f * P) : -88);
	if (gate[t] < 200)
		gate[t] = 200;
}

// ------------------------------------------------------------------------------------------------ audio
void App::render(float* L, float* R) {
	blocks++;
	if (toastT)
		toastT--;
	if (hold && ++hold > (int) (0.45f * sr / BLOCK) && !newDone)
		newDone = true, newAll();
	if (kitTodo) { // SPLITTER's set, one voice a block (it takes a moment)
		int v = 8 - kitTodo--;
		const SplSet& S = SETS[s.sound[0][0] % NUM_SETS];
		kitKick = S.kick;
		kit[v] = splitter::build(splitter::voiceSeed(S.seed, v), 0.f, v, S.free);
		for (int y = 0; y < 48; y++)
			for (int x = 0; x < 48; x++)
				pic[v][y * 48 + x] = (uint8_t) (255.f * splitter::escape(-1.5f + 3.f * (x + .5f) / 48, -1.5f + 3.f * (y + .5f) / 48, kit[v].cr, kit[v].ci, 32));
	}
	if (dirty && !playing)
		refresh();
	if (playing) {
		phase -= BLOCK;
		if (phase <= 0.f)
			phase += period(), onStep();
	}
	for (int i = 0; i < nPend;) {
		if ((pend[i].delay -= BLOCK) < 0) {
			Pend p = pend[i];
			pend[i] = pend[--nPend];
			fire(p);
		} else
			i++;
	}
	for (int t = 1; t < NT; t++)
		if (gate[t] > 0 && (gate[t] -= BLOCK) <= 0)
			for (int& n : sounding[t]) {
				if (n >= 0)
					noteOff(t, n);
				n = -1;
			}
	// ---- the tracks
	float x[NT][BLOCK] = {}, j[JC_PARTS][JC_BLOCK];
	if (jHeat > 0.f) { // the JIANT core only while one of its sounds is about
		jHeat -= BLOCK / sr;
		jc_render(j);
		for (int t = 0; t < NT; t++) {
			float g = t == 0 ? 1.5f : t == T_BASS ? 2.6f : 1.5f, pk = 0.f;
			if (t && (s.sound[t][0] == 4 || s.sound[t][0] == 12) && !s.engine[t])
				g *= 2.5f; // (PAD and FM STRINGS are made very quiet)
			for (int i = 0; i < BLOCK; i++)
				x[t][i] += j[t][i] * g, pk = std::fabs(j[t][i]) > pk ? std::fabs(j[t][i]) : pk;
			if (pk > 1e-4f && jHeat < 0.5f)
				jHeat = 0.5f;
		}
	}
	if (!s.engine[0] || spl[0].active)
		for (int v = 0; v < 8; v++) {
			static const float VL[8] = {0.95f, 0.72f, 0.5f, 0.5f, 0.3f, 0.34f, 0.6f, 0.42f};
			if (spl[v].active)
				for (int i = 0; i < BLOCK; i++)
					x[0][i] += VL[v] * spl[v].next();
			if (ghost[v].active)
				for (int i = 0; i < BLOCK; i++)
					x[0][i] += VL[v] * ghost[v].next();
		}
	beben.beatSec = 60.f / s.bpm;
	beben.render(x[T_BASS]);
	mel.render(x[T_MEL]);
	pad.render(x[T_PAD]);
	static const float MIX[NT] = {0.6f, 0.5f, 0.4f, 0.24f};
	float dry[BLOCK] = {}, send[BLOCK] = {};
	for (int t = 0; t < NT; t++) {
		float g = MIX[t] * s.level[t] * s.level[t] * 1.5f, se = g * (t == T_DRUMS ? 0.15f : t == T_BASS ? 0.f : 0.6f), pk = 0.f;
		for (int i = 0; i < BLOCK; i++) {
			float y = x[t][i];
			dry[i] += g * y, send[i] += se * y;
			pk = std::fabs(y) > pk ? std::fabs(y) : pk;
		}
		trackPeak[t] = pk > trackPeak[t] ? pk : trackPeak[t] * 0.995f;
		for (int i = 0; i < BLOCK; i += 2)
			scope[t][(scopeW + i / 2) & 511] = x[t][i];
	}
	scopeW = (scopeW + BLOCK / 2) & 511;
	fx.process(dry, send, L, R, s.echo, s.reverb, s.drive, s.filter, DIV_STEPS[s.echoDiv & 3] * 15.f / s.bpm, master * master * 1.25f);
	for (float& h : hitGlow)
		h *= 0.996f;
}

// ------------------------------------------------------------------------------------------------ the panel
void App::button(int b, bool down) {
	if (b == B_OCTP) { // NEW: a tap the track, held everything
		if (down)
			hold = 1, newDone = false;
		else {
			if (hold && !newDone)
				newTrack(track);
			hold = 0;
		}
		return;
	}
	if (!down)
		return;
	auto go = [&](int p, bool two) {
		sub = page == p && two ? !sub : 0;
		page = p;
	};
	switch (b) {
		case B_OCTM: undo(); break;
		case B_HOME: go(P_MAIN, false); break;
		case B_SEL: go(P_TRACK, true); break;
		case B_ENV: go(P_SOUND, true); break;
		case B_GLO: go(P_STYLE, false); break;
		case B_ARP: go(P_SONG, false); break;
		case B_SEQ: go(P_STEPS, false); break;
		case B_FX: go(P_FXPAGE, true); break;
		case B_SAVE: go(P_SAVEPAGE, false); break;
		case B_LFO:
			s.lock ^= 1 << track;
			say(s.lock >> track & 1 ? "LOCK" : "UNLOCK", TRK[track]);
			break;
		case B_EDIT:
			s.mute ^= 1 << track;
			if (s.mute >> track & 1)
				trackOff(track);
			say(s.mute >> track & 1 ? "MUTE" : "UNMUTE", TRK[track]);
			break;
		case B_PLAY:
			playing = !playing;
			if (playing)
				step = -1, phase = 0.f, cycle = 0, nPend = 0;
			else {
				allOff();
				rec = false, step = -1, dirty = true;
			}
			break;
		case B_REC:
			rec = !rec;
			if (rec && !playing)
				button(B_PLAY, true);
			say(rec ? "REC" : "REC OFF", rec ? TRK[track] : "");
			break;
		default: break;
	}
}
void App::turn(int e, int d) {
	if (!d)
		return;
	switch (e) {
		case E_SELECT:
			if (page == P_STEPS && track == T_DRUMS && voice + d >= 0 && voice + d < 8)
				voice += d;
			else {
				int o = track;
				track = clampi(track + (d > 0 ? 1 : -1), 0, NT - 1);
				if (o != track)
					sub = 0, voice = d > 0 ? 0 : 7;
			}
			break;
		case E_PRESETS: setStyle(s.set.style + d); say(STYLES[s.set.style].shortName); break;
		case E_ALGO: {
			int en = s.engine[track];
			s.sound[track][en] = (uint8_t) wrapi(s.sound[track][en] + d, numSounds(track, en));
			s.manual |= 1 << track;
			loadSound(track);
			say(soundName(track, en, s.sound[track][en]));
			break;
		}
		default: knob(e - E_K1, d); break;
	}
}
static void add(float& v, int d, float st, float a, float b) { v = clampf(v + st * (float) d, a, b); }

void App::knob(int k, int d) {
	int t = track;
	auto dens = [&](int x) {
		add(s.knobs.dens[x], d, 0.02f, 0.f, 1.f), dirty = true;
		if (s.pat.edited[x])
			say("OWN NOTES: NO DENS");
	};
	auto cut = [&]() {
		if (t == T_BASS)
			return;
		add(s.knobs.cut[t], d, 0.02f, 0.f, 1.f), dirty = true;
	};
	auto swing = [&]() { add(s.swing, d, 0.01f, 0.5f, 0.75f); };
	switch (page) {
		case P_MAIN: dens(k); break;
		case P_TRACK:
			if (sub) {
				if (k == 0)
					dens(t);
				else if (k == 1)
					cut();
				else if (k == 2)
					swing();
				else
					s.lockChords = d > 0;
				break;
			}
			if (t == T_MEL) {
				pushUndo(120);
				if (k == 0)
					s.set.motivGroup = clampi(s.set.motivGroup + d, -1, motivGroupCount() - 1);
				else if (k == 1)
					add(s.set.motivVary, d, 0.05f, 0.f, 1.f);
				else if (k == 2)
					add(s.set.motivRange, d, 0.05f, 0.f, 1.f);
				else
					s.set.motivOct = clampi(s.set.motivOct + d, -2, 2);
				gen(T_MEL);
				break;
			}
			if (k == 0)
				dens(t);
			else if (k == 1) {
				pushUndo(121 + t);
				int& m = t == T_DRUMS ? s.set.drumMode : t == T_BASS ? s.set.bassMode : s.set.padMode;
				// (without HIRN, the last of each list)
				m = wrapi(m + d, (t == T_DRUMS ? (int) NUM_GROOVES : t == T_BASS ? NUM_BASS_MODES : NUM_PAD_MODES) - 1);
				gen(t);
			} else if (k == 2) {
				if (t == T_BASS)
					s.knobs.bassOct = clampi(s.knobs.bassOct + d, -2, 2), dirty = true;
				else
					cut();
			} else
				swing();
			break;
		case P_STYLE:
			if (k == 0) {
				int e = wrapi(STYLES[s.set.style].era + d, NUM_ERAS), l[NUM_STYLES];
				if (stylesInEra(e, l, NUM_STYLES) > 0)
					setStyle(l[0]);
			} else if (k == 1)
				setStyle(s.set.style + d);
			else if (k == 2)
				add(s.bpm, d, 1.f, 50.f, 200.f);
			else
				setKey(s.set.key.root + (s.set.key.minor ? 0 : 12) + d);
			break;
		case P_STEPS: {
			pushUndo(110 + t);
			bake(t);
			int i = stepSel;
			dirty = true;
			if (t == T_DRUMS) {
				Hit& h = s.pat.drum[voice][i];
				if (h.vel <= 0.f)
					break;
				if (k == 0)
					add(h.vel, d, 0.04f, 0.08f, 1.f);
				else if (k == 1)
					h.ratchet = (uint8_t) clampi(h.ratchet + d, 1, 8);
				else if (k == 2)
					add(h.chance, d, 0.05f, 0.05f, 1.f);
				else
					add(h.off, d, 0.03f, -0.45f, 0.45f);
			} else if (t < T_PAD) {
				Note& n = (t == T_BASS ? s.pat.bass : s.pat.mel)[i];
				if (n.pitch < 0)
					break;
				if (k == 0) {
					int sc = scaleOf(s.set), p = n.pitch;
					for (int z = 0; z < (d > 0 ? d : -d); z++)
						do
							p += d > 0 ? 1 : -1;
						while (!inScale(p, sc, s.set.key.root));
					n.pitch = (int8_t) clampi(p, 20, 100);
					if (!playing)
						noteOff(t, sounding[t][0]), noteOn(t, sounding[t][0] = n.pitch, n.vel, false, false), gate[t] = (int) (0.25f * sr);
				} else if (k == 1)
					add(n.len, d, 0.5f, 0.5f, 16.f);
				else if (k == 2)
					add(n.vel, d, 0.04f, 0.08f, 1.f);
				else
					add(n.chance, d, 0.05f, 0.05f, 1.f);
			} else {
				PadEv& e = s.pat.pad[i];
				if (e.pitch[0] < 0)
					break;
				if (k == 0) { // the next inversion
					int8_t* p = e.pitch;
					int n = 0;
					while (n < PAD_VOICES && p[n] >= 0)
						n++;
					int a = 0;
					for (int z = 1; z < n; z++)
						if (d > 0 ? p[z] < p[a] : p[z] > p[a])
							a = z;
					p[a] = (int8_t) clampi(p[a] + (d > 0 ? 12 : -12), 36, 96);
				} else if (k == 1)
					add(e.len, d, 0.5f, 0.5f, 16.f);
				else if (k == 2)
					add(e.vel, d, 0.04f, 0.08f, 1.f);
				else
					add(e.chance, d, 0.05f, 0.05f, 1.f);
			}
			break;
		}
		case P_SONG:
			if (k == 0)
				rowSel = clampi(rowSel + d, 0, s.rows - 1);
			else if (k == 1)
				s.part[rowSel] = (int8_t) wrapi(s.part[rowSel] + d, NUM_PARTS), s.songOwn = true;
			else if (k == 2)
				s.bars[rowSel] = (int8_t) clampi((s.bars[rowSel] & ~1) + 2 * d, 2, 32), s.songOwn = true;
			else {
				s.songMode = d > 0;
				songRow = rowSel, songBar = -1, jumpRow = rowSel;
				if (songBar < 0)
					songBar = 0;
				say(s.songMode ? "SONG PLAYS" : "LOOP PLAYS");
			}
			break;
		case P_SOUND:
			if (sub) {
				if (k == 0)
					add(s.level[t], d, 0.02f, 0.f, 1.f);
				else if (k == 1 && t)
					s.manual &= ~(1 << t), autoSounds(), say("SOUND BY STYLE");
				else if (k == 1)
					s.manual &= ~1, autoSounds(), say("SOUND BY STYLE");
				break;
			}
			if (k == 0) {
				trackOff(t);
				s.engine[t] = d > 0;
			} else if (k == 1) {
				turn(E_ALGO, d);
				toastT = 0;
				break;
			} else
				add(k == 2 ? s.tone[t] : s.decay[t], d, 0.05f, -1.f, 1.f);
			if (t == T_DRUMS && !s.engine[0] && k > 1)
				break; // (SPLITTER takes them with each hit)
			loadSound(t);
			break;
		case P_FXPAGE:
			if (sub) {
				if (k == 0)
					s.echoDiv = clampi(s.echoDiv + d, 0, 3);
				break;
			}
			if (k == 0) {
				add(s.filter, d, 0.04f, -1.f, 1.f);
				if (std::fabs(s.filter) < 0.021f)
					s.filter = 0.f;
			} else
				add(k == 1 ? s.echo : k == 2 ? s.reverb : s.drive, d, 0.02f, 0.f, 1.f);
			break;
		default: break;
	}
}

void App::playKey(int k, bool down) {
	int t = track;
	if (t == T_DRUMS) {
		int v = white(k);
		if (!down || v < 0)
			return;
		v &= 7;
		voice = v;
		hit(v, 0.85f);
		if (rec && playing && step >= 0 && !s.songMode) {
			pushUndo(130);
			bake(0);
			int st = (step + (phase < 0.5f * period() ? 1 : 0)) % LEN;
			Hit& h = s.pat.drum[v][st];
			h = Hit(), h.vel = 0.85f;
			dirty = true;
		}
		return;
	}
	if (!down) {
		for (int8_t& n : keyNote[k]) {
			if (n >= 0)
				noteOff(t, n);
			n = -1;
		}
		if (recStep[k] >= 0) {
			float len = clampf((float) (blocks - recAt[k]) * BLOCK / period(), 0.5f, 16.f);
			int st = recStep[k];
			if (t == T_PAD)
				s.pat.pad[st].len = len;
			else
				(t == T_BASS ? s.pat.bass : s.pat.mel)[st].len = len;
			recStep[k] = -1, dirty = true;
		}
		return;
	}
	int n = 53 + k + (t == T_BASS ? -24 + 12 * s.knobs.bassOct : t == T_MEL ? 12 * s.set.motivOct : 0);
	n = clampi(n, 12, 110);
	int8_t* p = keyNote[k];
	p[0] = (int8_t) n;
	if (t == T_PAD) { // one finger, a chord of the key
		int sc = scaleOf(s.set), q = snapToScale(n, sc, s.set.key.root), c = 0;
		p[0] = (int8_t) q;
		for (int z = q + 1, deg = 0; c < 2 && z < q + 14; z++)
			if (inScale(z, sc, s.set.key.root) && ++deg % 2 == 0)
				p[++c] = (int8_t) z;
	}
	for (int z = 0; z < 4; z++)
		if (p[z] >= 0)
			noteOn(t, p[z], 0.8f, false, false);
	if (rec && playing && step >= 0 && !s.songMode) {
		pushUndo(130 + t);
		bake(t);
		int st = (step + (phase < 0.5f * period() ? 1 : 0)) % LEN;
		if (t == T_PAD) {
			PadEv& e = s.pat.pad[st];
			e = PadEv();
			for (int z = 0; z < 4; z++)
				e.pitch[z] = p[z];
		} else {
			Note& e = (t == T_BASS ? s.pat.bass : s.pat.mel)[st];
			e = Note(), e.pitch = (int8_t) clampi(n - (t == T_BASS ? 12 * s.knobs.bassOct : 0), 0, 127);
		}
		recStep[k] = (int8_t) st, recAt[k] = blocks;
		dirty = true;
	}
}
void App::key(int k, bool down) {
	if (k < 0 || k >= KEYS)
		return;
	int w = white(k), b = black(k);
	// a held note is let go whatever page is up
	if (!down && (keyNote[k][0] >= 0 || recStep[k] >= 0)) {
		playKey(k, false);
		return;
	}
	if (page == P_STEPS) {
		if (!down)
			return;
		if (w >= 0)
			toggleStep(w);
		else if (b < 8) {
			if (track == T_DRUMS)
				voice = b, hit(b, 0.8f);
			else if (b < 4)
				track = b;
		} else if (b < 10) {
			bar = clampi(bar + (b == 9 ? 1 : -1), 0, BARS - 1);
			stepSel = bar * STEPS + stepSel % STEPS;
		} else { // CLR: the bar of this line
			pushUndo(-1);
			bake(track);
			for (int i = bar * STEPS; i < (bar + 1) * STEPS; i++) {
				if (track == T_DRUMS)
					s.pat.drum[voice][i] = Hit();
				else if (track == T_PAD)
					s.pat.pad[i] = PadEv();
				else
					(track == T_BASS ? s.pat.bass : s.pat.mel)[i] = Note();
			}
			dirty = true;
			say("BAR CLEARED");
		}
		return;
	}
	if (page == P_SONG) {
		if (!down)
			return;
		if (w >= 0 && w < s.rows) {
			rowSel = w;
			if (s.songMode && playing)
				jumpRow = w;
			else
				songRow = w, songBar = 0;
		} else if (b >= 0 && b < NUM_FORMS)
			loadForm(b), s.songOwn = true, say(FORMS[b].name);
		return;
	}
	if (page == P_SAVEPAGE) {
		if (down && w >= 0)
			w < 8 ? (void) load(w) : (void) save(w - 8);
		return;
	}
	playKey(k, down);
}

// ------------------------------------------------------------------------------------------------ the screen
typedef uint16_t Px;
static constexpr Px C(int r, int g, int b) { return (Px) ((r >> 3) << 11 | (g >> 2) << 5 | b >> 3); }
static const Px BG = C(13, 14, 18), BOX = C(33, 35, 41), OFF = C(38, 40, 47), TX = C(242, 243, 247), DIM = C(150, 153, 165), RED = C(255, 74, 74),
                YEL = C(255, 210, 60), GRN = C(70, 220, 110), ORG = C(255, 140, 42), SELBG = C(30, 33, 42), NOW = C(105, 108, 120), BLU = C(70, 200, 230),
                VIO = C(150, 130, 255);
static const Px TC[NT] = {C(139, 126, 255), C(184, 242, 58), C(95, 224, 200), C(224, 119, 158)};
static const Px PC[NUM_PARTS] = {BLU, GRN, RED, VIO, YEL, C(150, 153, 165)};
static uint16_t* FB;
static Px mixc(Px a, Px b, float t) {
	int k = (int) (t * 32.f);
	int r = ((a >> 11) * k + (b >> 11) * (32 - k)) >> 5, g = ((a >> 5 & 63) * k + (b >> 5 & 63) * (32 - k)) >> 5, l = ((a & 31) * k + (b & 31) * (32 - k)) >> 5;
	return (Px) (r << 11 | g << 5 | l);
}
static void rect(int x, int y, int w, int h, Px c) {
	int x1 = x + w > W ? W : x + w, y1 = y + h > H ? H : y + h;
	x = x < 0 ? 0 : x, y = y < 0 ? 0 : y;
	for (int j = y; j < y1; j++)
		for (int i = x; i < x1; i++)
			FB[j * W + i] = c;
}
static void box(int x, int y, int w, int h, Px c) { // round corners
	rect(x + 3, y, w - 6, h, c);
	rect(x + 1, y + 1, 2, h - 2, c), rect(x + w - 3, y + 1, 2, h - 2, c);
	rect(x, y + 3, 1, h - 6, c), rect(x + w - 1, y + 3, 1, h - 6, c);
}
static int textW(const Font& f, const char* t) {
	int w = 0;
	for (; *t; t++)
		w += f.w[(*t < 32 || *t > 126 ? '?' : *t) - 32];
	return w;
}
/** al: 0 left, 1 centre, 2 right; y the middle of the line */
static void text(const Font& f, int x, int y, const char* t, Px c, int al = 0) {
	x -= al == 1 ? textW(f, t) / 2 : al == 2 ? textW(f, t) : 0;
	y -= f.h / 2;
	for (; *t; t++) {
		int i = (*t < 32 || *t > 126 ? '?' : *t) - 32, w = f.w[i], st = (w + 1) / 2;
		const uint8_t* p = f.px + f.at[i];
		for (int j = 0; j < f.h; j++)
			for (int k = 0; k < w; k++) {
				int a = p[j * st + k / 2];
				a = k & 1 ? a & 15 : a >> 4;
				int X = x + k, Y = y + j;
				if (a && X >= 0 && X < W && Y >= 0 && Y < H)
					FB[Y * W + X] = a == 15 ? c : mixc(c, FB[Y * W + X], a / 15.f);
			}
		x += w;
	}
}
static void fit(const Font& f, const Font& f2, int x, int y, int w, const char* t, Px c, int al) {
	const Font& u = textW(f, t) <= w ? f : f2;
	char b[32];
	snprintf(b, sizeof b, "%s", t);
	for (size_t n = strlen(b); n > 1 && textW(u, b) > w; n--)
		b[n - 1] = 0;
	text(u, x, y, b, c, al);
}
static void head(const char* l, const char* r, Px c, const char* m = "") {
	rect(0, 0, W, 28, BOX);
	text(FL, 6, 14, l, c), text(FM, 234, 14, r, TX, 2);
	if (*m)
		text(FM, 228 - textW(FM, r), 14, m, DIM, 2);
}
static void ring(int cx, int cy, float v, Px c) {
	for (int y = -20; y <= 20; y++)
		for (int x = -20; x <= 20; x++) {
			float r = std::sqrt((float) (x * x + y * y)), a = clampf(20.4f - r, 0.f, 1.f) * clampf(r - 14.6f, 0.f, 1.f);
			if (a <= 0.f)
				continue;
			float an = std::atan2((float) -x, (float) y) / 6.2831853f; // 0 at the bottom, clockwise
			an = an < 0.f ? an + 1.f : an;
			if (an < 0.125f || an > 0.875f)
				continue;
			Px& p = FB[(cy + y) * W + cx + x];
			p = mixc((an - 0.125f) / 0.75f <= v ? c : OFF, p, a);
		}
}
struct Knob {
	const char* name;
	char val[14];
	float f; // < 0: a field
	Px c;
};
static void knobs(const Knob* k) {
	rect(0, 171, W, 1, OFF);
	for (int i = 0; i < 4; i++) {
		int x = 30 + 60 * i;
		if (!*k[i].name)
			continue;
		if (k[i].f < 0.f) {
			box(x - 28, 180, 56, 32, BOX);
			fit(FM, FS, x, 196, 53, k[i].val, TX, 1);
		} else {
			ring(x, 195, k[i].f, k[i].c);
			text(FS, x, 196, k[i].val, TX, 1);
		}
		fit(FS, FS, x, 228, 59, k[i].name, k[i].c, 1);
	}
}
static Knob pct(const char* n, float v, Px c) {
	Knob k{n, "", v, c};
	snprintf(k.val, sizeof k.val, "%d", (int) (v * 100.f + 0.5f));
	return k;
}
static Knob bip(const char* n, float v, Px c) {
	Knob k{n, "", 0.5f + 0.5f * v, c};
	int x = (int) std::lround(v * 100.f);
	snprintf(k.val, sizeof k.val, "%s%d", x > 0 ? "+" : "", x);
	return k;
}
static Knob field(const char* n, const char* v, Px c) {
	Knob k{n, "", -1.f, c};
	snprintf(k.val, sizeof k.val, "%s", v);
	return k;
}
static Knob num(const char* n, int v, Px c, const char* f = "%d") {
	Knob k{n, "", -1.f, c};
	snprintf(k.val, sizeof k.val, f, v);
	return k;
}
static void line(int x0, int y0, int x1, int y1, Px c) { // two pixels thick
	int dx = std::abs(x1 - x0), dy = std::abs(y1 - y0), n = dx > dy ? dx : dy;
	for (int i = 0; i <= n; i++)
		rect(x0 + (n ? (x1 - x0) * i / n : 0), y0 + (n ? (y1 - y0) * i / n : 0), 2, 2, c);
}

static void chordRow(const Pattern& p, int cur) {
	for (int i = 0; i < BARS; i++) {
		char b[12];
		chordName(p.bar[i], b, sizeof b);
		if (i == cur)
			box(4 + 58 * i, 30, 56, 19, BOX);
		fit(FS, FS, 32 + 58 * i, 40, 55, b, i == cur ? TX : DIM, 1);
	}
}
void App::drawMain() {
	char b[16], k[8];
	snprintf(b, sizeof b, "%d BPM", (int) (s.bpm + 0.5f));
	keyName(s.set.key, k, sizeof k);
	head(STYLES[s.set.style].shortName, k, TX, textW(FL, STYLES[s.set.style].shortName) < 120 ? b : "");
	int bn = step >= 0 ? step / STEPS : 0;
	chordRow(s.pat, bn);
	for (int t = 0; t < NT; t++) {
		int y = 53 + 29 * t;
		bool mu = s.mute >> t & 1;
		Px c = mu ? NOW : TC[t];
		if (t == track)
			box(0, y, W, 27, SELBG);
		text(FS, 5, y + 14, TRK4[t], c);
		float on[STEPS] = {};
		for (int i = 0; i < STEPS; i++) {
			int g = bn * STEPS + i;
			float len = 0.f;
			if (t == T_DRUMS) {
				for (int v = 0; v < DRUMS; v++) {
					float a = play.drum[v][g].vel * (v < CH ? 1.f : 0.5f);
					on[i] = a > on[i] ? a : on[i];
				}
			} else if (t == T_PAD ? play.pad[g].pitch[0] >= 0 : (t == T_BASS ? play.bass : play.mel)[g].pitch >= 0) {
				on[i] = 1.f;
				len = t == T_PAD ? play.pad[g].len : (t == T_BASS ? play.bass : play.mel)[g].len;
				for (int q = i + 1; q < STEPS && q < i + (int) (len + 0.5f); q++)
					on[q] = 0.4f;
			}
		}
		for (int i = 0; i < STEPS; i++) {
			Px q = on[i] > 0.f ? mixc(c, OFF, 0.25f + 0.75f * clampf(on[i], 0.f, 1.f)) : OFF;
			if (step >= 0 && step % STEPS == i)
				q = on[i] > 0.f && !mu ? TX : NOW;
			rect(47 + 11 * i + i / 4, y + 5, 9, 18, q);
		}
		if (s.lock >> t & 1)
			box(230, y + 8, 8, 12, YEL);
		else if (s.pat.edited[t])
			rect(232, y + 12, 5, 5, DIM); // own notes
	}
	Knob kn[4];
	for (int t = 0; t < NT; t++)
		kn[t] = pct(t == T_MEL ? "MELO" : TRK[t], s.knobs.dens[t], TC[t]);
	knobs(kn);
}
void App::drawTrack() {
	Px c = TC[track];
	char b[16];
	const char* mode = track == T_DRUMS ? GROOVE_NAMES[s.set.drumMode] : track == T_BASS ? BASS_MODES[s.set.bassMode] : track == T_PAD ? PAD_MODES[s.set.padMode]
	                 : s.set.motivGroup < 0 ? "AUTO" : motivGroupShort(s.set.motivGroup);
	snprintf(b, sizeof b, "BAR %d", step >= 0 ? step / STEPS + 1 : 1);
	head(TRK[track], mode, c, textW(FM, mode) < 70 ? b : "");
	chordRow(s.pat, step >= 0 ? step / STEPS : 0);
	const int y0 = 53, y1 = 168;
	for (int i = 0; i <= 64; i += 4)
		rect(4 + i * 58 / 16, y0, 1, y1 - y0, i % 16 ? OFF : C(58, 61, 72));
	if (track == T_DRUMS) {
		for (int v = 0; v < DRUMS; v++)
			for (int i = 0; i < LEN; i++)
				if (play.drum[v][i].vel > 0.f)
					rect(4 + i * 58 / 16, y0 + 2 + 14 * v, 3, 11, i == step ? TX : mixc(c, BG, 0.3f + 0.7f * play.drum[v][i].vel));
	} else {
		int lo = 127, hi = 0;
		auto each = [&](auto f) {
			for (int i = 0; i < LEN; i++)
				if (track == T_PAD) {
					for (int8_t n : play.pad[i].pitch)
						if (n >= 0)
							f(i, (int) n, play.pad[i].len);
				} else {
					const Note& n = (track == T_BASS ? play.bass : play.mel)[i];
					if (n.pitch >= 0)
						f(i, (int) n.pitch, n.len);
				}
		};
		each([&](int, int n, float) { lo = n < lo ? n : lo, hi = n > hi ? n : hi; });
		if (hi - lo < 12)
			lo = (lo + hi) / 2 - 6, hi = lo + 12;
		each([&](int i, int n, float len) {
			int x = 4 + i * 58 / 16, w = (int) (len * 58.f / 16.f) - 1, y = y1 - 6 - (n - lo) * (y1 - y0 - 8) / (hi - lo);
			rect(x, y, w < 3 ? 3 : x + w > 236 ? 236 - x : w, 5, step >= i && step < i + (int) (len + 0.9f) ? TX : c);
		});
	}
	if (step >= 0)
		rect(4 + step * 58 / 16, y0, 2, y1 - y0, RED);
	Knob dn = pct("DENS", s.knobs.dens[track], c), ct = pct("CUT", s.knobs.cut[track], c), sw = pct("SWING", s.swing, c);
	if (s.pat.edited[track])
		dn = field("DENS", "OWN", c);
	sw.f = (s.swing - 0.5f) * 4.f;
	Knob none{"", "", -1.f, c};
	if (sub) {
		Knob k[4] = {dn, track == T_BASS ? none : ct, sw, field("CHORDS", s.lockChords ? "LOCK" : "FREE", c)};
		knobs(k);
	} else if (track == T_MEL) {
		Knob k[4] = {field("MOTIF", mode, c), pct("VARY", s.set.motivVary, c), pct("RANGE", s.set.motivRange, c), num("OCT", s.set.motivOct, c, "%+d")};
		knobs(k);
	} else {
		Knob k[4] = {dn, field(track == T_DRUMS ? "GROOVE" : "MODE", mode, c), track == T_BASS ? num("OCT", s.knobs.bassOct, c, "%+d") : ct, sw};
		knobs(k);
	}
}
void App::drawSteps() {
	static const char* const VO[DRUMS] = {"BD", "SD", "CP", "RS", "CH", "OH", "TM", "PC"};
	static const char* const VN[DRUMS] = {"KICK", "SNARE", "CLAP", "RIM", "HI-HAT", "OPEN HAT", "TOM", "PERC"};
	Px c = TC[track];
	char b[16];
	snprintf(b, sizeof b, "BAR %d/4", bar + 1);
	head(track == T_DRUMS ? VN[voice] : TRK[track], b, c);
	int sel = stepSel % STEPS, now = step >= 0 && step / STEPS == bar && !s.songMode ? step % STEPS : -1;
	Knob k[4] = {{"", "", -1.f, c}, {"", "", -1.f, c}, {"", "", -1.f, c}, {"", "", -1.f, c}};
	if (track == T_DRUMS) {
		for (int r = 0; r < DRUMS; r++) {
			int y = 32 + 17 * r;
			if (r == voice)
				rect(0, y - 1, W, 17, C(38, 38, 62));
			text(FS, 5, y + 8, VO[r], r == voice ? TX : DIM);
			for (int i = 0; i < STEPS; i++) {
				const Hit& h = base.drum[r][bar * STEPS + i];
				Px q = h.vel > 0.f ? mixc(c, OFF, 0.35f + 0.65f * h.vel) : i % 4 ? OFF : C(50, 53, 62);
				if (i == now)
					q = h.vel > 0.f ? TX : NOW;
				rect(32 + 13 * i, y + 1, 11, 13, q);
				if (r == voice && i == sel)
					rect(32 + 13 * i, y + 13, 11, 2, ORG);
			}
		}
		const Hit& h = base.drum[voice][stepSel];
		if (h.vel > 0.f) {
			k[0] = pct("LEVEL", h.vel, c), k[1] = num("ROLL", h.ratchet, c, "x%d"), k[2] = pct("CHANCE", h.chance, c), k[3] = bip("TIMING", h.off / 0.45f, c);
		}
	} else {
		int lo = 127, hi = 0;
		for (int i = bar * STEPS; i < (bar + 1) * STEPS; i++)
			for (int z = 0; z < 4; z++) {
				int n = track == T_PAD ? base.pad[i].pitch[z] : z ? -1 : (track == T_BASS ? base.bass : base.mel)[i].pitch;
				if (n >= 0)
					lo = n < lo ? n : lo, hi = n > hi ? n : hi;
			}
		if (hi < lo)
			lo = hi = track == T_BASS ? 40 : 66;
		if (hi - lo < 12)
			lo = (lo + hi) / 2 - 6, hi = lo + 12;
		for (int i = 0; i < STEPS; i++)
			rect(9 + 14 * i, 32, 13, 134, i == now ? NOW : i == sel ? C(58, 52, 44) : i % 4 ? C(24, 26, 32) : C(33, 35, 41));
		for (int i = 0; i < STEPS; i++)
			for (int z = 0; z < 4; z++) {
				int g = bar * STEPS + i, n = track == T_PAD ? base.pad[g].pitch[z] : z ? -1 : (track == T_BASS ? base.bass : base.mel)[g].pitch;
				if (n < 0)
					continue;
				float len = track == T_PAD ? base.pad[g].len : (track == T_BASS ? base.bass : base.mel)[g].len;
				int w = (int) (len * 14.f) - 1, x = 9 + 14 * i;
				rect(x, 158 - (n - lo) * 122 / (hi - lo), x + w > 233 ? 233 - x : w < 5 ? 5 : w, 7, i == sel ? ORG : c);
			}
		const Note& n = (track == T_BASS ? base.bass : base.mel)[stepSel];
		const PadEv& e = base.pad[stepSel];
		int p = track == T_PAD ? e.pitch[0] : n.pitch;
		if (p >= 0) {
			char v[12];
			snprintf(v, sizeof v, "%s%d", NOTE_NAMES[p % 12], p / 12 - 1);
			float len = track == T_PAD ? e.len : n.len;
			k[0] = field(track == T_PAD ? "SHAPE" : "NOTE", v, c);
			snprintf(v, sizeof v, len == (int) len ? "%.0f" : "%.1f", len);
			k[1] = field("LENGTH", v, c);
			k[2] = pct("LEVEL", track == T_PAD ? e.vel : n.vel, c), k[3] = pct("CHANCE", track == T_PAD ? e.chance : n.chance, c);
		}
	}
	knobs(k);
	if (!*k[0].name)
		text(FS, 120, 200, "WHITE KEYS: STEPS 1-16", DIM, 1);
}
void App::drawStyle() {
	int era = STYLES[s.set.style].era, l[NUM_STYLES], n = stylesInEra(era, l, NUM_STYLES), cur = 0;
	for (int i = 0; i < n; i++)
		if (l[i] == s.set.style)
			cur = i;
	char b[16], k[8];
	snprintf(b, sizeof b, "%d/%d", cur + 1, n);
	head(ERA_NAMES[era], b, ORG);
	int top = clampi(cur - 2, 0, n > 6 ? n - 6 : 0);
	for (int i = 0; i < 6 && top + i < n; i++) {
		const Style& st = STYLES[l[top + i]];
		int y = 32 + 23 * i;
		bool on = top + i == cur;
		if (on)
			box(3, y, 234, 22, ORG);
		fit(FM, FS, 10, y + 11, 180, st.name, on ? BG : TX, 0);
		snprintf(b, sizeof b, "%d", (int) st.bpm);
		text(FM, 230, y + 11, b, on ? BG : DIM, 2);
	}
	keyName(s.set.key, k, sizeof k);
	Knob kn[4] = {field("ERA", ERA_NAMES[era], ORG), field("STYLE", STYLES[s.set.style].shortName, ORG), num("BPM", (int) (s.bpm + 0.5f), ORG), field("KEY", k, ORG)};
	knobs(kn);
}
void App::drawSong() {
	int total = 0, at = 0;
	for (int i = 0; i < s.rows; i++) {
		if (i < songRow)
			at += s.bars[i];
		total += s.bars[i];
	}
	char b[20];
	bool run = s.songMode;
	snprintf(b, sizeof b, "BAR %d/%d", at + songBar + 1, total);
	head("SONG", run ? b : "LOOP", ORG);
	int x = 6;
	for (int i = 0; i < s.rows; i++) {
		int w = s.bars[i] * 228 / total;
		rect(x, 34, w > 3 ? w - 2 : 1, 14, run && i == songRow ? PC[s.part[i]] : mixc(PC[s.part[i]], BG, 0.4f));
		x += w;
	}
	if (run)
		rect(6 + (at + songBar) * 228 / total, 31, 2, 20, TX);
	int top = rowSel >= 8 ? 4 : 0;
	for (int i = 0; i < 8 && top + i < s.rows; i++) {
		int r = top + i, X = 4 + (i % 2) * 118, Y = 55 + (i / 2) * 29;
		bool now = run && r == songRow;
		Px c = PC[s.part[r]];
		if (r == rowSel)
			box(X - 2, Y - 2, 118, 30, TX);
		box(X, Y, 114, 26, now ? c : BOX);
		rect(X, Y + 4, 4, 18, c);
		text(FM, X + 10, Y + 13, PART_NAMES[s.part[r]], now ? BG : TX);
		snprintf(b, sizeof b, "%d", s.bars[r]);
		text(FM, X + 107, Y + 13, b, now ? BG : DIM, 2);
	}
	Knob k[4] = {num("ROW", rowSel + 1, ORG), field("PART", PART_NAMES[s.part[rowSel]], ORG), num("BARS", s.bars[rowSel], ORG), field("PLAY", run ? "SONG" : "LOOP", ORG)};
	knobs(k);
}
void App::drawSound() {
	Px c = TC[track];
	int e = s.engine[track], i = s.sound[track][e];
	char b[16];
	snprintf(b, sizeof b, "%d/%d", i + 1, numSounds(track, e));
	head(engineName(track, e), b, c);
	fit(FM, FS, 120, 41, 230, soundName(track, e, i), TX, 1);
	if (track == T_DRUMS && !e) { // the Julia sets the drums are made of
		for (int v = 0; v < 8; v++) {
			int X = 10 + 57 * (v % 4), Y = 56 + 56 * (v / 4);
			for (int y = 0; y < 48; y++)
				for (int x = 0; x < 48; x++) {
					float a = pic[v][y * 48 + x] / 255.f;
					Px q = a >= 0.999f ? mixc(TX, c, 0.2f + 0.8f * hitGlow[v]) : mixc(c, BG, clampf(a * 1.6f, 0.f, 1.f) * (0.45f + 0.55f * hitGlow[v]));
					FB[(Y + y) * W + X + x] = q;
				}
			if (v == voice)
				rect(X, Y + 50, 48, 2, ORG);
		}
	} else if (track == T_DRUMS) { // DRUM-X's own picture of its kit
		const uint16_t* p = jc_kit_picture(232, 112);
		for (int y = 0; y < 112; y++)
			for (int x = 0; x < 232; x++) {
				uint16_t q = p[y * 232 + x];
				FB[(55 + y) * W + 4 + x] = (uint16_t) (q >> 8 | q << 8);
			}
	} else {
		box(5, 54, 230, 112, C(20, 22, 28));
		int st = 0;
		const float* w = scope[track];
		auto at = [&](int k) { return w[(scopeW + k) & 511]; };
		for (int k = 1; k < 280 && !st; k++) // from a rising zero crossing
			if (at(k - 1) < 0.f && at(k) >= 0.f)
				st = k;
		int ly = 110;
		for (int x = 0; x < 224; x++) {
			int y = 110 - (int) clampf(at(st + x) * 52.f, -52.f, 52.f);
			line(8 + x, ly, 8 + x, y, c);
			ly = y;
		}
	}
	if (sub) {
		Knob k[4] = {pct("LEVEL", s.level[track], c), field("SOUND", s.manual >> track & 1 ? "OWN" : "AUTO", c), {"", "", -1.f, c}, {"", "", -1.f, c}};
		knobs(k);
		return;
	}
	Knob k[4] = {field("ENGINE", track == T_DRUMS && !e ? "SPLIT" : engineName(track, e), c), num("SOUND", i + 1, c), bip(track ? "TONE" : "TUNE", s.tone[track], c), bip("DECAY", s.decay[track], c)};
	knobs(k);
}
void App::drawFx() {
	char b[16];
	head("FX", DIVS[s.echoDiv & 3], ORG, "ECHO");
	snprintf(b, sizeof b, "%s", s.filter < 0.f ? "LOW PASS" : s.filter > 0.f ? "HIGH PASS" : "FILTER OFF");
	text(FM, 120, 42, b, TX, 1);
	// the filter's curve, with the echo's repeats under it
	int ly = 100;
	for (int x = 0; x < 228; x++) {
		float f = x / 228.f * 10.f, fc = s.filter < 0.f ? 10.f + s.filter * 7.5f : s.filter * 7.5f, y = 1.f; // octaves over 20 Hz
		if (s.filter < 0.f)
			y = 1.f / (1.f + std::exp2(2.f * (f - fc)));
		else if (s.filter > 0.f)
			y = 1.f / (1.f + std::exp2(2.f * (fc - f)));
		int Y = 108 - (int) (y * 44.f);
		if (x)
			line(5 + x, ly, 6 + x, Y, ORG);
		ly = Y;
	}
	float a = 1.f;
	int gap = (int) (10.f + 9.f * DIV_STEPS[s.echoDiv & 3]);
	for (int x = 8; x < 230; x += gap) {
		int h = (int) (46.f * a);
		rect(x, 166 - h, 6, h, x == 8 ? TX : mixc(BLU, BG, 0.4f + 0.6f * a));
		a = x == 8 ? s.echo : a * 0.55f;
		if (a < 0.03f)
			break;
	}
	Knob none{"", "", -1.f, ORG};
	if (sub) {
		Knob k[4] = {field("TIME", DIVS[s.echoDiv & 3], ORG), none, none, none};
		knobs(k);
		return;
	}
	Knob k[4] = {bip("FILTER", s.filter, ORG), pct("ECHO", s.echo, BLU), pct("REVERB", s.reverb, VIO), pct("DRIVE", s.drive, RED)};
	knobs(k);
}
void App::drawSave() {
	head("SAVE", "8 SLOTS", ORG);
	for (int i = 0; i < SLOTS; i++) {
		int X = 4 + (i % 2) * 118, Y = 33 + (i / 2) * 38;
		bool on = slot[i].magic == SLOT_MAGIC;
		box(X, Y, 114, 35, BOX);
		char b[24];
		snprintf(b, sizeof b, "%d", i + 1);
		text(FL, X + 7, Y + 17, b, on ? ORG : NOW);
		if (on) {
			const Song& q = slot[i].s;
			char k[8];
			keyName(q.set.key, k, sizeof k);
			fit(FS, FS, X + 26, Y + 10, 86, STYLES[clampi(q.set.style, 0, NUM_STYLES - 1)].shortName, TX, 0);
			snprintf(b, sizeof b, "%d %s", (int) (q.bpm + 0.5f), k);
			text(FS, X + 26, Y + 26, b, DIM);
		} else
			text(FS, X + 26, Y + 17, "EMPTY", NOW);
	}
	text(FS, 120, 201, "WHITE KEYS 1-8: LOAD", TX, 1);
	text(FS, 120, 223, "WHITE KEYS 9-16: SAVE", TX, 1);
}

void App::leds() {
	const uint8_t FULL = 255, MID = 110, LOW = 28;
	for (int k = 0; k < KEYS; k++) {
		int w = white(k), b = black(k);
		uint8_t v = 0;
		if (page == P_STEPS) {
			if (w >= 0) {
				int g = bar * STEPS + w;
				float a = track == T_DRUMS ? base.drum[voice][g].vel : track == T_PAD ? (base.pad[g].pitch[0] >= 0 ? 0.8f : 0.f) : ((track == T_BASS ? base.bass : base.mel)[g].pitch >= 0 ? 0.8f : 0.f);
				v = a > 0.f ? (uint8_t) (60.f + 120.f * a) : 0;
				if (g == step && !s.songMode)
					v = FULL;
			} else if (b < 8)
				v = b == (track == T_DRUMS ? voice : track) ? FULL : track == T_DRUMS || b < 4 ? LOW : 0;
			else
				v = LOW;
		} else if (page == P_SONG) {
			v = w >= 0 && w < s.rows ? (s.songMode && w == songRow ? FULL : w == rowSel ? MID : LOW) : b >= 0 && b < NUM_FORMS ? (b == s.form ? MID : LOW) : 0;
		} else if (page == P_SAVEPAGE) {
			v = w < 0 ? 0 : w < 8 ? (slot[w].magic == SLOT_MAGIC ? MID : 0) : LOW;
		} else if (track == T_DRUMS) {
			if (w >= 0)
				v = w < 8 ? (uint8_t) (LOW + (FULL - LOW) * hitGlow[w]) : 0;
		} else {
			// what sounds, folded onto the keys
			for (int n : sounding[track])
				if (n >= 0 && (n - 53 + 120) % 12 == k % 12 && (k >= 12 || n < 53 + 12 || track == T_BASS) && k < 24)
					v = MID;
			if (inScale(53 + k, scaleOf(s.set), s.set.key.root) && !v)
				v = LOW;
			if (keyNote[k][0] >= 0)
				v = FULL;
		}
		led[k] = v;
	}
	uint8_t* b = led + KEYS;
	for (int i = 0; i < NUM_BUTTONS; i++)
		b[i] = LOW;
	static const int BTN[] = {B_HOME, B_SEL, B_SEQ, B_GLO, B_ARP, B_ENV, B_FX, B_SAVE};
	b[BTN[page]] = FULL;
	if (s.lock >> track & 1)
		b[B_LFO] = FULL;
	if (s.mute >> track & 1)
		b[B_EDIT] = FULL;
	b[B_PLAY] = playing ? (step >= 0 && step % 4 == 0 ? FULL : MID) : LOW;
	b[B_REC] = rec ? FULL : LOW;
	if (hold)
		b[B_OCTP] = FULL;
}
void App::draw() {
	FB = fb;
	rect(0, 0, W, H, BG);
	switch (page) {
		case P_TRACK: drawTrack(); break;
		case P_STEPS: drawSteps(); break;
		case P_STYLE: drawStyle(); break;
		case P_SONG: drawSong(); break;
		case P_SOUND: drawSound(); break;
		case P_FXPAGE: drawFx(); break;
		case P_SAVEPAGE: drawSave(); break;
		default: drawMain(); break;
	}
	if (rec)
		box(W / 2 - 5, 4, 10, 10, RED);
	if (toastT) {
		int w = textW(FM, toast) + 24;
		w = w > 232 ? 232 : w;
		box(120 - w / 2 - 2, 94, w + 4, 36, BG);
		box(120 - w / 2, 96, w, 32, ORG);
		fit(FM, FS, 120, 112, w - 8, toast, BG, 1);
	}
	leds();
}
} // namespace gfm
