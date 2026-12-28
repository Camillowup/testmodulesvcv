// SPDX-License-Identifier: GPL-3.0-only
// GENRA PLAY: the pattern, the generators, the song, the sounds. (The card: Store.cpp. The panel: Panel.cpp.)
#include "App.hpp"
#include <cstdarg>
#include <cstdio>

namespace gp {
using namespace gfm;
using namespace hh;

static int wrapi(int v, int n) { return ((v % n) + n) % n; }
static int clampi(int v, int a, int b) { return v < a ? a : v > b ? b : v; }
static const int TRACK_OF[NUM_GROUPS] = {T_DRUMS, T_DRUMS, T_DRUMS, T_BASS, T_MEL, T_PAD};

// ------------------------------------------------------------------------------------------------ the sounds
static const FunkeSound UPRIGHT = {"UPRIGHT", M_PLUCK, 0.25f, 0.25f, 1300, 0.7f, 0.f, 0.3f, 0.002f, 1.f, 1.f, 0.12f, 0.f, 1.1f};
static const FunkeSound EBASS = {"E-BASS", M_PLUCK, 0.55f, 0.6f, 2600, 0.8f, 0.f, 0.3f, 0.001f, 1.f, 1.f, 0.1f, 0.f, 1.0f};
static const int BASS_OF[8] = {2, 0, 3, 5, 6, -1, -2, 7}; // SUB 808 ANALOG REESE ACID (UPRIGHT E-BASS) GROWL
static const int MEL_OF[8] = {0, 2, 3, 4, 5, 6, 7, 8};
static const FunkeSound PADS_[8] = {
    {"BASS", M_SAW, 0.3f, 0.f, 420, 0.8f, 0.4f, 1.f, 0.12f, 1.f, 1.f, 0.5f, 0.05f, 0.5f},
    {"CELLO", M_SAW, 0.5f, 0.f, 900, 0.8f, 0.3f, 1.f, 0.16f, 1.f, 1.f, 0.5f, 0.10f, 0.42f},
    {"VIOLA", M_SAW, 0.65f, 0.f, 1600, 0.7f, 0.2f, 1.f, 0.18f, 1.f, 1.f, 0.55f, 0.10f, 0.36f},
    {"VIOLIN", M_SAW, 0.8f, 0.f, 2800, 0.7f, 0.f, 1.f, 0.18f, 1.f, 1.f, 0.6f, 0.12f, 0.30f},
    {"BRASS", M_SAW, 0.35f, 0.2f, 700, 1.1f, 1.8f, 0.5f, 0.06f, 0.9f, 0.8f, 0.3f, 0.06f, 0.42f},
    {"ORGAN", M_ORGAN, 0.35f, 0.1f, 3200, 0.7f, 0.f, 1.f, 0.02f, 1.f, 1.f, 0.2f, 0.05f, 0.45f},
    {"CHOIR", M_FLUTE, 1.f, 0.15f, 2000, 0.8f, 0.f, 1.f, 0.25f, 1.f, 1.f, 0.7f, 0.12f, 0.5f},
    {"SYNTH", M_SQUARE, 0.45f, 0.f, 1100, 1.2f, 1.2f, 1.2f, 0.2f, 1.5f, 0.85f, 0.7f, 0.05f, 0.32f},
};

void App::setModel(int t, int m) {
	m = clampi(m, 0, 7);
	model[t] = (uint8_t) m;
	preSel[t] = -1;
	if (t == 0) {
		if (BASS_OF[m] >= 0)
			bas = BEBENS[BASS_OF[m]];
		else
			fun[0] = m == 5 ? UPRIGHT : EBASS;
	} else if (t == 1)
		fun[1] = FUNKES[MEL_OF[m]];
	else
		fun[2] = PADS_[m];
	sendSound(t);
}
void App::sendSound(int t) {
	if (t == 0) {
		bool pl = BASS_OF[model[0]] < 0;
		if (pl != dsp->bassPluck)
			dsp->push(CM_OFF, 0);
		dsp->beben.snd = bas, dsp->pluck.snd = fun[0];
		dsp->bassPluck = pl;
	} else if (t == 1)
		dsp->mel.snd = fun[1];
	else
		dsp->pad.snd = fun[2];
}
/** SOUND's thirteen knobs: where each one's number is. */
float* App::sndPar(int t, int k, float& lo, float& hi, bool& lg, const char*& name) {
	static const char* const N[13] = {"TIMBRE", "BITE", "SUB", "CUTOFF", "RESO", "ENV", "GLIDE", "DRIVE", "ATTACK", "DECAY", "SUSTAIN", "RELEASE", "LEVEL"};
	name = N[k], lo = 0.f, hi = 1.f, lg = false;
	auto r = [&](float& x, float a, float b, bool l = false) { lo = a, hi = b, lg = l; return &x; };
	if (t == 0 && BASS_OF[model[0]] >= 0)
		switch (k) {
			case 0: return r(bas.shape, 0.f, 1.f);
			case 1: return bas.top ? r(bas.topLvl, 0.f, 1.f) : r(bas.bodyLvl, 0.f, 1.f);
			case 2: return r(bas.subLvl, 0.f, 1.f);
			case 3: return r(bas.cut, 60.f, 8000.f, true);
			case 4: return r(bas.q, 0.6f, 12.f, true);
			case 5: return r(bas.fenv, 0.f, 5.f);
			case 6: return r(bas.glide, 0.002f, 0.4f, true);
			case 7: return r(bas.drive, 0.f, 1.f);
			case 8: return r(bas.a, 0.001f, 1.f, true);
			case 9: return r(bas.d, 0.05f, 4.f, true);
			case 10: return r(bas.s, 0.f, 1.f);
			case 11: return r(bas.r, 0.02f, 2.f, true);
			default: return r(dsp->c.level[X_BASS], 0.f, 1.f);
		}
	FunkeSound& f = fun[t];
	switch (k) {
		case 0: return r(f.timbre, 0.f, 1.f);
		case 1: return r(f.bite, 0.f, 1.f);
		case 2: name = "VIBRATO"; return r(f.vib, 0.f, 0.6f);
		case 3: return r(f.cut, 100.f, 12000.f, true);
		case 4: return r(f.q, 0.6f, 8.f, true);
		case 5: return r(f.fenv, 0.f, 4.f);
		case 6: case 7: name = "-"; return nullptr;
		case 8: return r(f.a, 0.001f, 2.f, true);
		case 9: return r(f.d, 0.05f, 4.f, true);
		case 10: return r(f.s, 0.f, 1.f);
		case 11: return r(f.r, 0.02f, 3.f, true);
		default: return r(dsp->c.level[X_BASS + t], 0.f, 1.f);
	}
}
/** The sounds that fit the style. */
void App::autoSounds() {
	const Style& st = STYLES[set.style];
	auto is = [&](const char* w) { return strstr(st.name, w) != nullptr; };
	bool techno = st.era == E_TECHNO;
	int b = 2;
	switch (st.bass) {
		case BM_808: case BM_DRILL: b = 1; break;
		case BM_WALK: b = 5; break;
		case BM_SUB: b = 0; break;
		case BM_FUNK: case BM_OCTAVE: b = 6; break;
		default: break;
	}
	if (is("Acid"))
		b = 4;
	else if (is("Dubstep") || is("Riddim") || is("Neuro"))
		b = 7;
	else if (is("Drum & Bass") || is("Jungle") || is("Bassline"))
		b = 3;
	static const int MO[5] = {6, 0, 2, 0, 4}; // STAB LEAD BELL JAZZ RIFF
	static const int PA[3] = {3, 0, 6};
	setModel(0, b), setModel(1, techno && st.mel == MM_STAB ? 6 : MO[clampi(st.mel, 0, 4)]), setModel(2, st.pad == PM_STAB ? 5 : PA[clampi(st.pad, 0, 2)]);
	int d = 0;
	if (is("Schranz") || is("Industrial") || is("Hard"))
		d = 11;
	else if (is("Bass") || is("Break") || is("Jungle") || is("Neuro") || is("Halftime"))
		d = 12;
	else if (is("Minimal") || is("House") || is("Garage") || is("2-Step"))
		d = 10;
	else if (is("Dub"))
		d = 9;
	else if (techno)
		d = 8;
	else if (is("Lo-Fi") || is("Dilla") || is("Abstract") || is("Drumless") || is("Trip"))
		d = 4;
	else if (trapStyle(set.style))
		d = 6;
	else if (st.era == E_80)
		d = 13;
	else if (is("Jazz") || is("Soul"))
		d = 5;
	else if (is("Dark") || is("Grimy"))
		d = 2;
	if (kitNo < 15 && kitNo != d)
		loadKit(d);
}

// ------------------------------------------------------------------------------------------------ undo, the notes
void App::say(const char* fmt, ...) {
	va_list a;
	va_start(a, fmt);
	vsnprintf(toast, sizeof toast, fmt, a);
	va_end(a);
	toastAt = now, toastOn = true, dirty = true;
}
void App::touch() { stale = true, dirty = true; }
void App::pushUndo(int kind) {
	if (kind >= 0 && kind == unKind && now - unAt < 1200) { // turning a knob is one step to undo
		unAt = now;
		return;
	}
	unKind = kind, unAt = now;
	Undo& u = un[unTop];
	u.s = S(), u.slot = cur, u.set = set, u.bpm = dsp->c.bpm, u.swing = dsp->c.swing;
	unTop = (unTop + 1) & 7;
	unN = unN < 8 ? unN + 1 : 8;
}
void App::undo() {
	if (!unN) {
		say("NO MORE UNDO");
		return;
	}
	unTop = (unTop + 7) & 7, unN--;
	const Undo& u = un[unTop];
	slot[u.slot] = u.s;
	if (!songMode)
		cur = u.slot;
	set = u.set, dsp->c.bpm = u.bpm, dsp->c.swing = u.swing;
	unKind = -1;
	touch();
	say("UNDO");
}
static uint32_t hashSeed(uint32_t s, int g) {
	uint32_t h = (s + 1u) * 2654435761u ^ (uint32_t) (g + 1) * 0x9e3779b9u;
	h ^= h >> 16, h *= 0x7feb352du, h ^= h >> 15;
	return h ? h : 1u;
}
static bool laneOf(int g, int v) { return g == S_KICK ? v == KICK : g == S_SNARE ? v == SNARE || v == CLAP || v == RIM : v == CH || v == OH || v == TOM || v == PERC; }

/** Makes a group's notes from its seed; the locked steps stay. */
void App::rollGroup(Slot& s, int g) {
	tmp2 = s.p;
	int t = TRACK_OF[g];
	Seed& sd = s.seed[g];
	if (sd.gen == GN_GENRA) {
		tmp = s.p;
		Settings q = set;
		if (g == S_MEL)
			q.motivSeed = hashSeed(sd.seed, 9) | 1u;
		bool ch = s.p.bar[0].valid();
		generate(tmp, t, q, none, pads, hashSeed(sd.seed, g), ch, dsp->c.bpm);
		if (t == T_DRUMS) {
			for (int v = 0; v < DRUMS; v++)
				if (laneOf(g, v))
					memcpy(s.p.drum[v], tmp.drum[v], sizeof tmp.drum[v]);
		} else if (t == T_BASS)
			memcpy(s.p.bass, tmp.bass, sizeof tmp.bass);
		else if (t == T_MEL)
			memcpy(s.p.mel, tmp.mel, sizeof tmp.mel);
		else
			memcpy(s.p.pad, tmp.pad, sizeof tmp.pad);
		if (!ch)
			memcpy(s.p.bar, tmp.bar, sizeof tmp.bar);
	} else
		algo(s, g);
	if (t != T_DRUMS || !s.p.edited[t])
		s.p.edited[t] = false;
	uint64_t lk = s.lock[g];
	int rot = sd.p[7] & 15;
	if (rot) { // ROTATE, within the bar
		tmp = s.p;
		for (int i = 0; i < LEN; i++) {
			int k = (i & ~15) | ((i + 16 - rot) & 15);
			if (t == T_DRUMS) {
				for (int v = 0; v < DRUMS; v++)
					if (laneOf(g, v))
						s.p.drum[v][i] = tmp.drum[v][k];
			} else if (t == T_BASS)
				s.p.bass[i] = tmp.bass[k];
			else if (t == T_MEL)
				s.p.mel[i] = tmp.mel[k];
			else
				s.p.pad[i] = tmp.pad[k];
		}
	}
	for (int i = 0; i < LEN && lk; i++)
		if (lk >> i & 1) {
			if (t == T_DRUMS) {
				for (int v = 0; v < DRUMS; v++)
					if (laneOf(g, v))
						s.p.drum[v][i] = tmp2.drum[v][i];
			} else if (t == T_BASS)
				s.p.bass[i] = tmp2.bass[i];
			else if (t == T_MEL)
				s.p.mel[i] = tmp2.mel[i];
			else
				s.p.pad[i] = tmp2.pad[i];
		}
	touch();
}

/** The generators beside GENRA's own: a rhythm and a line of scale steps, from the seed. */
void App::algo(Slot& s, int g) {
	const Seed& sd = s.seed[g];
	Rng r;
	r.seed(hashSeed(sd.seed, g + 20));
	float P[8];
	for (int i = 0; i < 8; i++)
		P[i] = (float) sd.p[i] * 0.01f;
	struct E {
		bool on;
		int deg;
		float vel, len;
	} e[LEN];
	for (E& x : e)
		x = {false, 0, 0.8f, 1.f};
	int span = 2 + (int) (P[1] * 12.f);
	float dens = P[0];
	switch (sd.gen) {
		case GN_EUCLID: { // so many hits spread evenly; ACCENT, a second ring, the walk of the notes
			int n = 1 + (int) (dens * 13.f), m = (int) (P[3] * 7.f), off = r.below(16), deg = r.below(span), up = r.chance(0.5f) ? 1 : -1;
			int of2 = r.below(16);
			for (int i = 0; i < LEN; i++) {
				int k = (i + off) & 15, k2 = (i + of2) & 15;
				bool a = (k * n) % 16 < n, b = m && (k2 * m) % 16 < m;
				if (a || b) {
					deg += up * (1 + (int) (P[4] * 3.f));
					if (deg >= span || deg < 0)
						up = -up, deg = clampi(deg, 0, span - 1);
					e[i] = {true, deg, a && (k & 3) == 0 ? 0.75f + 0.25f * P[2] : 0.75f - 0.4f * P[2], 1.f + 3.f * P[5]};
				}
			}
			break;
		}
		case GN_MARKOV: { // steps rather than leaps, a pull to the root
			int d = r.below(span), last = 1;
			for (int i = 0; i < LEN; i++) {
				float w = (i & 3) == 0 ? 1.5f : (i & 1) == 0 ? 1.f : 0.55f;
				if (i >= 32 && r.chance(P[5])) { // SELF-LOOP: the first half again
					e[i] = e[i - 32];
					continue;
				}
				if (!r.chance(dens * w))
					continue;
				int leap = r.chance(P[2]) ? 2 + r.below(1 + (int) (P[3] * 5.f)) : 1;
				int dir = r.chance(0.65f) ? last : -last;
				if (r.chance(P[4] * 0.6f))
					dir = d > 0 ? -1 : 1;
				d += dir * leap, last = dir;
				if (d < -2 || d >= span)
					d = clampi(d, -2, span - 1), last = -last;
				e[i] = {true, d, r.range(0.55f, 0.95f), 1.f + (float) r.below(3)};
			}
			break;
		}
		case GN_LIFE: { // Conway: each step reads a column of the board
			uint16_t b[8], n[8];
			for (uint16_t& x : b) {
				x = 0;
				for (int k = 0; k < 16; k++)
					x |= (uint16_t) (r.chance(0.15f + 0.45f * P[2]) << k);
			}
			for (int q = 0; q < 4; q++) {
				for (int k = 0; k < 16; k++) {
					int c = 0, top = 0;
					for (int y = 0; y < 8; y++)
						if (b[y] >> k & 1)
							c++, top = y;
					if (c && c > (int) ((1.f - dens) * 5.f))
						e[q * 16 + k] = {true, top * span / 8, clampf(0.5f + 0.12f * (float) c, 0.f, 1.f), 1.f + (float) (c & 1)};
				}
				for (int gen = 0; gen < 1 + (int) (P[3] * 3.f); gen++) {
					int alive = 0;
					for (int y = 0; y < 8; y++) {
						n[y] = 0;
						for (int k = 0; k < 16; k++) {
							int c = 0;
							for (int dy = -1; dy <= 1; dy++)
								for (int dx = -1; dx <= 1; dx++)
									if (dx || dy)
										c += b[(y + dy) & 7] >> ((k + dx) & 15) & 1;
							bool l = b[y] >> k & 1;
							bool nl = l ? c == 2 || c == 3 : c == 3 || (P[4] > 0.6f && c == 6);
							n[y] |= (uint16_t) (nl << k), alive += nl;
						}
					}
					memcpy(b, n, sizeof b);
					if (alive < 6) // it died out: a few new cells
						for (int k = 0; k < 8; k++)
							b[r.below(8)] |= (uint16_t) (1u << r.below(16));
				}
			}
			break;
		}
		case GN_ARP: {
			int st = P[2] < 0.33f ? 4 : P[2] < 0.66f ? 2 : 1, mode = r.below(3), k = 0;
			for (int i = 0; i < LEN; i += st, k++) {
				if ((i & 15) == 0)
					k = 0;
				if (r.uni() > 0.35f + 0.65f * dens)
					continue;
				int m = 1 + span / 2, q = mode == 0 ? k % m : mode == 1 ? m - 1 - k % m : (k % (2 * m) < m ? k % (2 * m) : 2 * m - 1 - k % (2 * m));
				e[i] = {true, q * 2, (k & 3) == 0 ? 0.9f : 0.65f, (float) st * (0.4f + 0.6f * P[3])};
			}
			break;
		}
		case GN_CALL: { // a call in bar one, the answer in bar two; then again, a little changed
			int d = r.below(span);
			for (int i = 0; i < 16; i++) {
				if (i < 10 + (int) (P[2] * 6.f) && r.chance(dens * ((i & 1) ? 0.7f : 1.2f)))
					d = clampi(d + r.below(5) - 2, 0, span - 1), e[i] = {true, d, r.range(0.65f, 0.95f), 1.f + (float) r.below(2)};
			}
			for (int i = 0; i < 16; i++) {
				e[16 + i] = e[i], e[16 + i].deg = e[i].deg - 1 - (int) (P[3] * 4.f);
				if (r.chance(P[4] * 0.5f))
					e[16 + i].on = !e[16 + i].on;
			}
			for (int i = 0; i < 32; i++) {
				e[32 + i] = e[i];
				if (r.chance(P[5] * 0.4f))
					e[32 + i].on = false;
			}
			e[60] = {true, 0, 0.9f, 3.f};
			break;
		}
		case GN_CANON: { // a phrase, and itself some steps later, higher
			int lag = 2 + 2 * (int) (P[2] * 4.f), up = (int) (P[3] * 6.f), d = r.below(span);
			for (int i = 0; i < 16; i++)
				if (r.chance(dens * ((i & 1) ? 0.4f : 0.9f)))
					d = clampi(d + r.below(5) - 2, 0, span - 1), e[i] = {true, d, 0.9f, 1.f};
			for (int i = 15; i >= 0; i--)
				if (e[i].on && !e[(i + lag) & 15].on)
					e[(i + lag) & 15] = {true, e[i].deg + up, 0.9f - 0.5f * P[4], 1.f};
			for (int i = 16; i < LEN; i++)
				e[i] = e[i & 15], e[i].deg += (i >> 4) == 2 ? (int) (P[5] * 3.f) : 0;
			break;
		}
		default: { // SHIFT: a shift register that now and then changes a bit
			uint16_t b = (uint16_t) (r.next() | 1u), q = (uint16_t) r.next();
			for (int i = 0; i < LEN; i++) {
				bool o = b >> 15 & 1;
				if (r.chance(P[2] * 0.3f))
					o = !o;
				b = (uint16_t) (b << 1 | o), q = (uint16_t) (q << 1 | (q >> 15 ^ (r.chance(P[3] * 0.3f) ? 1 : 0)));
				if ((b & 15) < (int) (dens * 16.f))
					e[i] = {true, (q & 15) * span / 16, 0.55f + 0.03f * (float) (b >> 4 & 15), 1.f + (float) (q >> 5 & 1)};
			}
			break;
		}
	}
	int t = TRACK_OF[g];
	if (t == T_DRUMS) {
		static const int MAIN_V[3] = {KICK, SNARE, CH}, ALT[3] = {KICK, RIM, OH};
		for (int v = 0; v < DRUMS; v++)
			if (laneOf(g, v))
				for (int i = 0; i < LEN; i++)
					s.p.drum[v][i] = Hit();
		for (int i = 0; i < LEN; i++)
			if (e[i].on) {
				Hit& h = s.p.drum[g != S_KICK && e[i].deg >= span - 1 ? ALT[g] : MAIN_V[g]][i];
				h.vel = e[i].vel;
			}
		return;
	}
	const Style& st = STYLES[set.style];
	int sc = scaleOf(set);
	for (int i = 0; i < LEN; i++) {
		const Chord& c = s.p.bar[i / STEPS];
		int root = c.valid() ? c.root : set.key.root;
		if (t == T_PAD) {
			PadEv& x = s.p.pad[i];
			x = PadEv();
			if (!e[i].on)
				continue;
			int tn[5], n = c.valid() ? tonesOf(c, tn) : 0;
			x.vel = e[i].vel * 0.85f, x.len = e[i].len + 1.f;
			for (int k = 0; k < PAD_VOICES && k < n; k++)
				x.pitch[k] = (int8_t) (52 + (e[i].deg > span / 2 ? 5 : 0) + wrapi(tn[k] - 52 - (e[i].deg > span / 2 ? 5 : 0), 12));
			if (!n)
				x.pitch[0] = (int8_t) (60 + root);
			continue;
		}
		Note& x = (t == T_BASS ? s.p.bass : s.p.mel)[i];
		x = Note();
		if (!e[i].on)
			continue;
		int n;
		if (t == T_BASS) {
			n = 36 + root - (root > 7 ? 12 : 0);
			int d = e[i].deg;
			n += d <= 0 || (i & 15) == 0 ? 0 : d < 3 ? 12 * (d & 1) : d < 6 ? 7 : scaleStep(sc, d) % 12;
			n = snapToScale(n, sc, set.key.root);
		} else {
			int base0 = st.melOct ? st.melOct : 66;
			n = base0 - wrapi(base0 - set.key.root, 12) + scaleStep(sc, e[i].deg);
			if ((i & 3) == 0 && c.valid()) { // on the beat: a note of the chord
				int tn[5], k = tonesOf(c, tn), bestN = n, best = 99;
				for (int j = 0; j < k; j++)
					for (int o = -1; o <= 1; o++) {
						int m = n - wrapi(n, 12) + wrapi(tn[j], 12) + 12 * o;
						if (std::abs(m - n) < best)
							best = std::abs(m - n), bestN = m;
					}
				n = bestN;
			}
		}
		x.pitch = (int8_t) clampi(n, 24, 100), x.vel = e[i].vel, x.len = e[i].len, x.acc = e[i].vel > 0.88f;
	}
}

static bool groupFree(const App& a, int g) {
	static const int RW[NUM_GROUPS] = {R_KICK, R_SNARE, R_HAT, R_BASS, R_MEL, R_PADS};
	return !(a.rowLock >> RW[g] & 1);
}
void App::roll(int g, bool tell) {
	static const char* const N[NUM_GROUPS] = {"KICK", "SNARE", "HAT", "BASS", "MELODY", "PADS"};
	S().seed[g].seed = (uint16_t) rng.below(10000);
	rollGroup(S(), g);
	if (tell)
		say("NEW %s", N[g]);
}
void App::newAll() {
	pushUndo(-1);
	Slot& s = S();
	bool tonal = groupFree(*this, S_BASS) && groupFree(*this, S_MEL) && groupFree(*this, S_PADS);
	if ((!lockChords && tonal) || !s.p.bar[0].valid()) { // new chords, when no track holds on to the old ones
		tmp = s.p;
		generate(tmp, -1, set, none, pads, rng.next(), false, dsp->c.bpm);
		memcpy(s.p.bar, tmp.bar, sizeof tmp.bar);
	}
	for (int g = 0; g < NUM_GROUPS; g++)
		if (groupFree(*this, g))
			roll(g, false);
	s.used = 1;
	say("NEW ALL");
}
void App::newRow(int r) {
	pushUndo(-1);
	switch (r) {
		case R_BREAK:
			dsp->c.bSeed = rng.next() | 1u;
			say("NEW BREAK DICE");
			break;
		case R_KISTE: kisteNext(); break;
		default: roll(r < 3 ? r : r - 1); break;
	}
}
void App::setStyle(int st) {
	pushUndo(100);
	set.style = wrapi(st, NUM_STYLES);
	const Style& s = STYLES[set.style];
	set.bassMode = s.bass == BM_808 ? 3 : s.bass == BM_WALK ? 2 : 0;
	set.padMode = s.pad, set.drumMode = 0;
	dsp->c.bpm = s.bpm, dsp->c.swing = s.swing;
	int k = unKind;
	uint32_t a = unAt;
	int top = unTop, n = unN;
	newAll();
	unTop = top, unN = n, unKind = k, unAt = a; // one step to undo
	autoSounds();
	autoSpeed();
	loadForm(autoForm(set.style));
	say("%s", s.shortName);
}
/** The key: the notes move with it (nearest way); 0..11 minor, 12..23 major. */
void App::setKey(int k) {
	pushUndo(101);
	k = wrapi(k, 24);
	int root = k % 12;
	bool minor = k < 12, turn = minor != set.key.minor;
	int d = wrapi(root - set.key.root, 12);
	if (d > 6)
		d -= 12;
	set.key.root = root, set.key.minor = minor;
	for (Slot& s : slot) {
		if (!s.used)
			continue;
		auto mv = [&](int8_t& n) {
			if (n >= 0)
				n = (int8_t) clampi(n + d, 0, 127);
		};
		for (int i = 0; i < LEN; i++) {
			mv(s.p.bass[i].pitch), mv(s.p.mel[i].pitch);
			for (int8_t& n : s.p.pad[i].pitch)
				mv(n);
		}
		for (Chord& c : s.p.bar)
			c.root = wrapi(c.root + d, 12);
		auto fold = [](Note* l, int lo, int hi) { // a line that has wandered comes back
			int sum = 0, n = 0;
			for (int i = 0; i < LEN; i++)
				if (l[i].pitch >= 0)
					sum += l[i].pitch, n++;
			int o = n && sum / n < lo ? 12 : n && sum / n > hi ? -12 : 0;
			for (int i = 0; i < LEN && o; i++)
				if (l[i].pitch >= 0)
					l[i].pitch = (int8_t) (l[i].pitch + o);
		};
		fold(s.p.bass, 28, 48), fold(s.p.mel, 58, 82);
	}
	if (turn) {
		Slot& s = S();
		tmp = s.p;
		generate(tmp, -1, set, none, pads, rng.next(), false, dsp->c.bpm);
		memcpy(s.p.bar, tmp.bar, sizeof tmp.bar);
		for (int g = S_BASS; g < NUM_GROUPS; g++)
			if (groupFree(*this, g))
				rollGroup(s, g);
	}
	touch();
}
void App::applySeed(int g) { rollGroup(S(), g); }

// ------------------------------------------------------------------------------------------------ edits by hand
/** What the knobs made of the track becomes its notes. */
void App::bake(int t) {
	Pattern& p = S().p;
	if (p.edited[t])
		return;
	hh::render(p, knobs, base);
	if (t == T_DRUMS) {
		for (int v = 0; v < DRUMS; v++)
			for (int i = 0; i < LEN; i++)
				p.drum[v][i] = base.drum[v][i], p.drum[v][i].prio = 0.f;
	} else if (t == T_PAD) {
		for (int i = 0; i < LEN; i++)
			p.pad[i] = base.pad[i], p.pad[i].prio = 0.f;
	} else
		for (int i = 0; i < LEN; i++) {
			Note& n = (t == T_BASS ? p.bass : p.mel)[i];
			n = (t == T_BASS ? base.bass : base.mel)[i], n.prio = 0.f;
			if (t == T_BASS && n.pitch >= 0)
				n.pitch = (int8_t) clampi(n.pitch - 12 * knobs.bassOct, 0, 127);
		}
	p.edited[t] = true;
}
/** A step on or off. r: a Row (KICK, SNARE, HAT: the lane that is there, else the first); r >= 100: drum voice r - 100. */
void App::toggle(int r, int i) {
	Slot& s = S();
	if (r == R_BREAK || r == R_KISTE) {
		pushUndo(110 + r);
		uint16_t& g = r == R_BREAK ? s.bGate : s.kGate;
		g ^= (uint16_t) (1u << (i & 15));
		touch();
		return;
	}
	pushUndo(110 + r);
	int t = r >= 100 || r < 3 ? T_DRUMS : r == R_BASS ? T_BASS : r == R_MEL ? T_MEL : T_PAD;
	bake(t);
	stepSel = i;
	const Chord& c = s.p.bar[i / STEPS];
	int root = c.valid() ? c.root : set.key.root;
	if (t == T_DRUMS) {
		if (r >= 100) {
			Hit& h = s.p.drum[r - 100][i];
			bool on = h.vel > 0.f;
			h = Hit();
			if (!on) {
				h.vel = 0.8f;
				if (!dsp->playing)
					dsp->push(CM_HIT, KIT_OF[r - 100], 0, 0.8f);
			}
		} else {
			bool any = false;
			for (int v = 0; v < DRUMS; v++)
				if (laneOf(r, v) && s.p.drum[v][i].vel > 0.f)
					any = true, s.p.drum[v][i] = Hit();
			if (!any) {
				static const int V[3] = {KICK, SNARE, CH};
				s.p.drum[V[r]][i].vel = 0.8f;
				if (!dsp->playing)
					dsp->push(CM_HIT, KIT_OF[V[r]], 0, 0.8f);
			}
		}
	} else if (t != T_PAD) {
		Note* l = t == T_BASS ? s.p.bass : s.p.mel;
		if (l[i].pitch >= 0)
			l[i] = Note();
		else {
			int p = -1;
			for (int k = i - 1; k >= (i & ~15) && p < 0; k--)
				p = l[k].pitch;
			if (p < 0)
				p = (t == T_BASS ? 36 : 60) + root - (t == T_BASS && root > 7 ? 12 : 0);
			l[i] = Note(), l[i].pitch = (int8_t) p, l[i].len = t == T_BASS ? 2.f : 1.f;
			if (!dsp->playing)
				dsp->push(CM_NOTE, t - 1, p, 0.8f);
		}
	} else {
		PadEv& e = s.p.pad[i];
		if (e.pitch[0] >= 0)
			e = PadEv();
		else {
			int tn[5], n = c.valid() ? tonesOf(c, tn) : 0;
			e = PadEv(), e.len = 4.f;
			for (int k = 0; k < PAD_VOICES && k < n; k++)
				e.pitch[k] = (int8_t) (54 + wrapi(tn[k] - 54, 12));
			if (!n)
				e.pitch[0] = (int8_t) (60 + root);
		}
	}
	touch();
}

// ------------------------------------------------------------------------------------------------ handing over
Bar* App::spare() {
	for (Bar& b : bar)
		if (&b != dsp->cur && &b != dsp->next)
			return &b;
	return nullptr;
}
const Loop* App::kisteNow(const Slot& s) const {
	int k = s.kiste >= 0 && kPad[s.kiste] >= 0 ? kPad[s.kiste] : kCur;
	return k >= 0 && loop[k].file >= 0 && loop[k].l.d ? &loop[k].l : nullptr;
}
void App::fillLoops(Bar& b, const Slot& s) {
	const Loop* k = kisteNow(s);
	b.kiste = k ? *k : Loop();
	int x = s.brk >= 0 ? s.brk : brk;
	b.brk = br[x].ok ? br[x].l : Loop(), b.brk2 = Loop();
	if (dsp->c.bMorph > 0.f)
		for (int i = 1; i < 8; i++)
			if (br[(x + i) & 7].ok) {
				b.brk2 = br[(x + i) & 7].l;
				break;
			}
	memcpy(dsp->c.bKind, br[x].kinds, 64);
	b.mute = s.mute, b.kGate = s.kGate, b.bGate = s.bGate;
}
void App::prepare() {
	Bar* b = spare();
	if (!b)
		return;
	hh::render(S().p, knobs, base);
	b->r = base;
	for (int i = 0; i < LEN; i++) {
		if (b->r.bass[i].pitch >= 0)
			b->r.bass[i].pitch = (int8_t) clampi(b->r.bass[i].pitch + 12 * oct[0], 12, 100);
		if (b->r.mel[i].pitch >= 0)
			b->r.mel[i].pitch = (int8_t) clampi(b->r.mel[i].pitch + 12 * oct[1], 24, 108);
		for (int8_t& n : b->r.pad[i].pitch)
			if (n >= 0)
				n = (int8_t) clampi(n + 12 * oct[2], 24, 108);
	}
	fillLoops(*b, S());
	b->off = 0, b->row = b->bar = b->kisteStep = 0;
	dsp->nextAtBar = false;
	dsp->next = b;
}
void App::prepareSong() {
	Bar* b = spare();
	if (!b || !rows)
		return;
	if (nextRow >= rows)
		nextRow = 0, nextBar = 0;
	const SongRow& w = row[nextRow];
	const Slot& s = slot[clampi(w.slot, 0, SLOTS - 1)];
	int nr = nextRow + 1 < rows ? nextRow + 1 : 0;
	tmp2 = s.p;
	int part = s.part < NUM_PARTS ? (int) s.part : (int) P_VERSE, np = slot[row[nr].slot].part;
	shapeBar(tmp2, part, nextBar, w.bars, w.fill, np < NUM_PARTS ? np : (int) P_VERSE, set.style, (uint32_t) (nextRow * 131 + 17 + nextBar));
	hh::render(tmp2, knobs, b->r);
	for (int i = 0; i < LEN; i++) {
		if (b->r.bass[i].pitch >= 0)
			b->r.bass[i].pitch = (int8_t) clampi(b->r.bass[i].pitch + 12 * oct[0], 12, 100);
		if (b->r.mel[i].pitch >= 0)
			b->r.mel[i].pitch = (int8_t) clampi(b->r.mel[i].pitch + 12 * oct[1], 24, 108);
	}
	fillLoops(*b, s);
	b->off = (nextBar % BARS) * STEPS, b->row = nextRow, b->bar = nextBar, b->kisteStep = nextBar * STEPS;
	if (++nextBar >= w.bars) {
		nextBar = 0;
		if (!songLoop)
			nextRow = nr;
	}
	dsp->nextAtBar = true;
	dsp->next = b;
}
void App::play(bool on) {
	if (on) {
		if (songMode && rows)
			startSong();
		else
			songMode = false, prepare(), stale = false;
		dsp->push(CM_PLAY);
	} else
		dsp->push(CM_STOP);
	dirty = true;
}
void App::startSong() {
	nextRow = clampi(rowSel, 0, rows - 1), nextBar = 0;
	prepareSong();
	seenBars = dsp->barsTaken;
	stale = false;
}

// ------------------------------------------------------------------------------------------------ the song
int App::freeSlot(int from) {
	for (int i = 0; i < SLOTS; i++)
		if (!slot[(from + i) % SLOTS].used)
			return (from + i) % SLOTS;
	return -1;
}
/** A part made from the pattern: shaped, with new notes for the free tracks when `fresh`. */
int App::addPart(int part, bool fresh) {
	int i = freeSlot(cur + 1);
	if (i < 0) {
		say("NO FREE PATTERN");
		return -1;
	}
	Slot& s = slot[i];
	const Slot& from = S();
	int mask = 0;
	if (fresh) {
		if (!(rowLock & 7))
			mask |= 1 << T_DRUMS;
		if (!(rowLock >> R_BASS & 1))
			mask |= 1 << T_BASS;
		if (!(rowLock >> R_MEL & 1))
			mask |= 1 << T_MEL;
		if (!(rowLock >> R_PADS & 1))
			mask |= 1 << T_PAD;
	}
	uint32_t seed = rng.next();
	makePart(tmp, from.p, part, mask, set, none, pads, seed, dsp->c.bpm);
	s = from;
	s.p = tmp;
	s.part = (uint8_t) part, s.used = 1;
	int n = 1;
	for (int k = 0; k < SLOTS; k++)
		if (k != i && slot[k].used && slot[k].part == part && slot[k].num >= n)
			n = slot[k].num + 1;
	s.num = (uint8_t) n;
	return i;
}
void App::loadForm(int f) { form = wrapi(f, NUM_FORMS); }
void App::makeSong() {
	pushUndo(-1);
	const SongForm& F = FORMS[form];
	int of[NUM_PARTS];
	for (int& x : of)
		x = -1;
	for (int k = 0; k < SLOTS; k++) // parts already there are taken
		if (slot[k].used && slot[k].part < NUM_PARTS && of[slot[k].part] < 0)
			of[slot[k].part] = k;
	rows = 0;
	for (int i = 0; i < F.n && rows < ROWS; i++) {
		int p = F.part[i];
		if (of[p] < 0)
			of[p] = addPart(p, false);
		if (of[p] < 0)
			break;
		row[rows].slot = (int8_t) of[p], row[rows].bars = (uint8_t) F.bars[i], row[rows].fill = i + 1 < F.n;
		rows++;
	}
	rowSel = 0;
	say("SONG: %s", F.name);
	if (songMode && dsp->playing)
		startSong();
	dirty = true;
}

// ------------------------------------------------------------------------------------------------ effects
void App::setHall(int h) {
	Ctl& c = dsp->c;
	if (h == 7) {
		c.freeze = !c.freeze;
		return;
	}
	hallType = h;
	static const float SZ[7] = {0.5f, 0.12f, 0.45f, 0.75f, 0.25f, 0.8f, 1.f}, DA[7] = {0.4f, 0.3f, 0.2f, 0.45f, 0.5f, 0.85f, 0.35f}, FB[7] = {0.7f, 0.5f, 0.78f, 0.86f, 0.72f, 0.88f, 0.94f}, PR[7] = {0.1f, 0.02f, 0.05f, 0.25f, 0.f, 0.2f, 0.4f};
	c.hallOn = h > 0;
	if (h)
		c.hallSize = SZ[h], c.hallDamp = DA[h], c.hallFb = FB[h], c.hallPre = PR[h];
}
void App::setEcho(int e) {
	Ctl& c = dsp->c;
	if (e == 6)
		c.pingpong = !c.pingpong;
	else if (e == 7)
		c.echoTape = !c.echoTape;
	else {
		static const float ST[6] = {3.f, 1.f, 2.f, 3.f, 4.f, 6.f};
		echoType = e, c.echoOn = e > 0;
		if (e)
			c.echoSteps = ST[e];
	}
}
void App::setColor(int k) { dsp->c.color = k; }
static float* fxVals(Ctl& c, int i) {
	float* v[16] = {&c.colorAmt, &c.width, &c.hallAmt, &c.hallSize, &c.hallDamp, &c.hallPre, &c.hallDuck, &c.hallFb, &c.echoAmt, &c.echoFb, &c.echoTone, &c.echoWow, &c.echoDuck, &c.djFilter, &c.hall[X_DRUMS], &c.echo[X_MEL]};
	return v[i];
}
void App::fxPreset(int i) {
	if (!fxp[i].ok)
		return;
	const FxPre& f = fxp[i];
	setColor(f.color), setHall(f.hall), setEcho(f.echo);
	dsp->c.pingpong = f.flags & 1, dsp->c.echoTape = f.flags >> 1 & 1;
	for (int k = 0; k < 16; k++)
		*fxVals(dsp->c, k) = f.v[k];
	fxSel = i;
}
void App::fxStore(int i) {
	FxPre& f = fxp[i];
	f.ok = 1, f.color = (uint8_t) dsp->c.color, f.hall = (uint8_t) hallType, f.echo = (uint8_t) echoType, f.flags = (uint8_t) (dsp->c.pingpong | dsp->c.echoTape << 1);
	for (int k = 0; k < 16; k++)
		f.v[k] = *fxVals(dsp->c, k);
	fxSel = i;
}

// ------------------------------------------------------------------------------------------------ the start
void App::defaults() {
	for (Slot& s : slot) {
		s.p.clear();
		s.used = 0, s.part = 255, s.num = 1, s.mute = 0, s.kiste = s.brk = s.fx = -1;
		s.kGate = s.bGate = 0xffff;
		for (Seed& x : s.seed)
			x = Seed();
		memset(s.lock, 0, sizeof s.lock);
	}
	set = Settings();
	set.key.root = 9, set.key.minor = true, set.keyAuto = false;
	knobs = Knobs();
	knobs.dens[T_DRUMS] = 0.6f;
	dsp->c.mute = 1u << R_BREAK; // a break is there when it is asked for
	cur = 0, rows = rowSel = 0, songMode = songLoop = false, rowLock = 0;
	for (int i = 0; i < 16; i++)
		keptOk[i] = 0;
}
void App::init(Dsp* d, Big* big, int16_t* mem, uint32_t memN, uint32_t seed) {
	dsp = d, pool = mem, poolSamples = memN;
	dsp->init(big);
	rng.seed(seed * 2654435761u + 77u);
	now = pl_ms();
	int16_t* p = mem;
	for (int16_t*& x : kMem)
		x = p, p += KCAP;
	for (int16_t*& x : bMem)
		x = p, p += BCAP;
	for (auto& a : kitMem)
		for (int16_t*& x : a)
			x = p, p += KITCAP;
	bFree = 8;
	for (LoopInfo& l : loop)
		l = LoopInfo(), l.file = -1, l.key = -1;
	for (int& x : kPad)
		x = -1;
	kCur = kNext = kPrev[0] = kPrev[1] = -1;
	kFolder = 15, kBars = 2, kSpot = ~0u, kFile = -1, browse = -1;
	kitNo = 14, lastKnob = -1, printTo = -1, jump = -1;
	for (auto& a : handNote)
		for (int& n : a)
			n = -1;
	page = back = P_MAIN, voice = 0, group = S_MEL, vb = 0, styleSel = 1, ask = -1, rollLo = 0, sndClipT = -1, sound = 0, seedLock = true;
	for (BrkInfo& b : br)
		b.file = -1;
	for (KitVoiceInfo& k : kitv)
		k.file = -1;
	defaults();
	for (int t = 0; t < 3; t++) {
		oct[t] = 0;
		for (int i = 0; i < 8; i++) { // the presets: every sound as it is, to be written over
			setModel(t, i);
			pre[t][i] = {true, (uint8_t) i, bas, fun[t]};
		}
	}
	dsp->c.kickDry = true, dsp->c.duck[X_PADS] = 0.4f;
	// the FX presets
	static const struct { uint8_t col, hall, echo, flags; float amt, size, ec, fb, hl; } X[8] = {
	    {C_OFF, 2, 3, 1, 0.5f, 0.45f, 0.45f, 0.4f, 0.5f}, {C_VINYL, 1, 3, 3, 0.45f, 0.2f, 0.4f, 0.4f, 0.45f}, {C_TAPE, 4, 2, 2, 0.4f, 0.3f, 0.5f, 0.5f, 0.4f}, {C_OFF, 6, 5, 1, 0.5f, 1.f, 0.55f, 0.6f, 0.65f},
	    {C_LOFI, 1, 3, 0, 0.35f, 0.15f, 0.4f, 0.4f, 0.4f}, {C_DRIVE, 0, 1, 1, 0.45f, 0.4f, 0.4f, 0.3f, 0.3f}, {C_CHORUS, 3, 4, 1, 0.5f, 0.8f, 0.4f, 0.45f, 0.55f}, {C_PHASER, 5, 3, 1, 0.6f, 0.8f, 0.5f, 0.55f, 0.55f}};
	for (int i = 0; i < 8; i++) {
		setColor(X[i].col), setHall(X[i].hall), setEcho(X[i].echo);
		dsp->c.pingpong = X[i].flags & 1, dsp->c.echoTape = X[i].flags >> 1 & 1;
		dsp->c.colorAmt = X[i].amt, dsp->c.hallSize = X[i].size, dsp->c.echoAmt = X[i].ec, dsp->c.echoFb = X[i].fb, dsp->c.hallAmt = X[i].hl;
		fxStore(i);
	}
	fxPreset(0);
	setStyle(1);
	unN = 0, toastOn = false;
	prepare();
	addJob(4, 0, 0, 0), addJob(4, 1, 0, 1); // two breaks of our own; C to H come from the card, or else are made too
	map = false;
}
void App::poll() {
	now = pl_ms();
	if (toastOn && now - toastAt > 1300)
		toastOn = false, dirty = true;
	if (shift && !shiftUsed && !map && now - shiftAt > 250)
		map = true, dirty = true;
	doJobs();
	if (printBuf && dsp->recN >= printLen)
		finishPrint();
	if (songMode && dsp->playing) {
		if (jump >= 0 || stale) { // what waits is out of date
			const Bar* w = dsp->next;
			if (jump >= 0)
				nextRow = jump, nextBar = 0, jump = -1;
			else if (w)
				nextRow = w->row, nextBar = w->bar;
			stale = false;
			hh::render(S().p, knobs, base), dirty = true;
			prepareSong();
			seenBars = dsp->barsTaken;
		} else if (dsp->barsTaken != seenBars) {
			seenBars = dsp->barsTaken;
			prepareSong();
		}
		if (const Bar* b = dsp->cur) {
			int r = clampi(b->row, 0, ROWS - 1);
			if (rowSel != r || cur != row[r].slot)
				rowSel = r, cur = row[r].slot, hh::render(S().p, knobs, base), dirty = true;
		}
	} else if (stale) {
		stale = false;
		prepare();
	}
}
void App::load(int pc) {
	cpu = pc;
	if (now - loadAt < 500)
		return;
	if (pc > 88 && dsp->c.voiceCap > 2)
		dsp->c.voiceCap--, loadAt = now;
	else if (pc < 65 && dsp->c.voiceCap < 4 && now - loadAt > 6000)
		dsp->c.voiceCap++, loadAt = now;
}
} // namespace gp
