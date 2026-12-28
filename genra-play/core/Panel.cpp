// SPDX-License-Identifier: GPL-3.0-only
// GENRA PLAY: pads, knobs, keys. One function (`cell`) says what a pad is; the lights and the map on the screen read it.
#include "App.hpp"
#include <cstdio>

namespace gp {
using namespace hh;
static int wrapi(int v, int n) { return ((v % n) + n) % n; }
static int clampi(int v, int a, int b) { return v < a ? a : v > b ? b : v; }
#define SN(b, ...) snprintf(b, 12, __VA_ARGS__)

static const uint32_t VI = 0x8b7bff, RE = 0xff5a4f, LI = 0xb6f23a, TE = 0x5de0c5, PI_ = 0xe8709f, OR = 0xff8a2a, YE = 0xffd23c, WH = 0xffffff, GR = 0x7a7e89, BL = 0x4f82ff, GN = 0x45d068, MG = 0xd95cf0, CY = 0x27b3b8;
const uint32_t ROWC[NUM_ROWS] = {VI, VI, VI, RE, LI, TE, PI_, OR};
static const uint32_t PARTC[6] = {0x3ec9e8, 0x49c952, 0xf5d535, 0x9a6be8, 0xeb5aa0, 0xe8483b};
static const uint32_t GRPC[8] = {GR, VI, VI, VI, VI, LI, TE, PI_};
static const char* const PAGES[8] = {"MAIN", "KISTE", "BREAK", "KIT", "SOUND", "FX", "SONG", "SEEDS"};
static const char* const ROWN[8] = {"KICK", "SNARE", "HAT", "BREAK", "BASS", "MELODY", "PADS", "KISTE"};
static const char* const KITN[8] = {"KICK", "SNARE", "RIM", "CLAP", "CH", "OH", "TOM", "PERC"};
static const char* const GENS[8] = {"GENRA", "EUCLID", "MARKOV", "LIFE", "ARP", "CALL", "CANON", "SHIFT"};
static const char* const GENP[8][4] = {{"-", "-", "-", "-"}, {"ACCENT", "2ND RING", "WALK", "LENGTH"}, {"LEAPS", "LEAP SIZE", "GRAVITY", "SELF-LOOP"}, {"CELLS", "SPEED", "HIGHLIFE", "-"},
                                       {"RATE", "GATE", "-", "-"}, {"LENGTH", "ANSWER", "CHANGE", "THIN OUT"}, {"LAG", "INTERVAL", "FADE", "TURN"}, {"FLIP", "WANDER", "-", "-"}};
static const char* const BASSN[8] = {"SUB", "808", "ANALOG", "REESE", "ACID", "UPRIGHT", "E-BASS", "GROWL"};
static const char* const MELN[8] = {"RHODES", "ORGAN", "BELL", "MARIMBA", "PLUCK", "SQUARE", "SAW LEAD", "FLUTE"};
static const char* const PADN[8] = {"BASS", "CELLO", "VIOLA", "VIOLIN", "BRASS", "ORGAN", "CHOIR", "SYNTH"};
static const char* const* const SNDN[3] = {BASSN, MELN, PADN};
static const uint32_t SNDC[3] = {LI, TE, PI_};
static const uint32_t MIXC[6] = {VI, RE, LI, TE, PI_, OR};
static const char* const MIXN[6] = {"DRUMS", "BREAK", "BASS", "MELODY", "PADS", "KISTE"};
static const char* const COLN[8] = {"OFF", "VINYL", "TAPE", "LO-FI", "DRIVE", "CHORUS", "PHASER", "ISO"};
static const char* const HALLN[8] = {"OFF", "ROOM", "PLATE", "HALL", "SPRING", "DARK", "BIG", "FREEZE"};
static const char* const ECHON[8] = {"OFF", "1/16", "1/8", "1/8 DOT", "1/4", "1/4 DOT", "PING PONG", "TAPE"};
static const char* const DJN_[8] = {"ECHO OUT", "STUT 1/4", "STUT 1/8", "STUT 1/16", "TAPE STOP", "BACK SPIN", "LOW CUT", "HIGH CUT"};
static const char* const REARN[8] = {"MIRROR", "BOUNCE", "HALVES", "THREES", "SNARES", "KICKS", "SKIP", "SCATTER"};
static const char* const GESTN[8] = {"REVERSE", "HALF TIME", "GATE", "LOOP", "TAPE STOP", "LOW PASS", "HIGH PASS", "TUNE"};
static const char* const REPN[8] = {"STRAIGHT", "TRIPLET", "FASTER", "SLOWER", "FADE", "UP", "DOWN", "PAN"};
static const char* const RATEN[8] = {"1/8", "1/8T", "1/16", "1/16T", "1/32", "1/32T", "1/64", "OFF"};
static const float RATEV[7] = {2.f, 1.3333f, 1.f, 0.6667f, 0.5f, 0.3333f, 0.25f};

uint32_t dim(uint32_t c, float k) {
	uint32_t o = 0;
	for (int s = 0; s < 24; s += 8)
		o |= (uint32_t) ((float) (c >> s & 255) * k) << s;
	return o;
}
static void put(Cell& x, const char* t, uint32_t c, int w = 1) {
	int i = 0;
	for (; t[i] && i < 10; i++)
		x.t[i] = t[i];
	x.t[i] = 0;
	x.rgb = c, x.w = (uint8_t) w;
}
static uint32_t lit(uint32_t c, bool on, float off = 0.16f) { return on ? c : dim(c, off); }

// ------------------------------------------------------------------------------------------------ what a pad is
int App::stepNow() const { return dsp->playing ? (dsp->step < 0 ? 0 : songMode && dsp->cur ? dsp->cur->off + (dsp->step & 15) : dsp->step) : -1; }
const char* App::slotName(int i, char* b) const {
	const Slot& s = slot[i];
	if (s.part < NUM_PARTS)
		snprintf(b, 12, "%s %d", PART_NAMES[s.part], s.num);
	else
		snprintf(b, 12, "GENRA %c%d", 'A' + i / 16, i % 16 + 1);
	return b;
}
/** SEEDS' choice as groups. */
int App::groups(int o[6]) const {
	if (group < 6) {
		o[0] = group;
		return 1;
	}
	int n = group == 6 ? 3 : 6;
	for (int i = 0; i < n; i++)
		o[i] = i;
	return n;
}
/** STEPS' piano roll: row 0 is the highest. */
int App::rollNote(int row) const {
	int sc = scaleOf(set), base = stepMode == 1 ? 36 : 60;
	int n = base + set.key.root - (set.key.root > 6 ? 12 : 0);
	return n + scaleStep(sc, rollLo + 7 - row);
}
int App::noteAt(int t, int i, int note) const {
	const Render& r = base;
	if (t < 3)
		return (t == 1 ? r.bass : r.mel)[i].pitch == note ? 1 : 0;
	for (int8_t p : r.pad[i].pitch)
		if (p == note)
			return 1;
	return 0;
}
void App::cell(int r, int c, Cell& x) {
	x = Cell();
	int i = c / 2, now16 = stepNow();
	char b[16];
	const Slot& s = slot[cur];
	const Ctl& k = dsp->c;
	bool odd = c & 1;
	if (c >= 16) {
		static const char* const L[3] = {"NEW", "LOCK", "MUTE"};
		if (c == 19)
			put(x, PAGES[r], page == r ? WH : dim(WH, 0.1f));
		else
			put(x, L[c - 16], c == 16 ? lit(ROWC[r], glow[r] && now - glowAt < 160, 0.4f) : c == 17 ? lit(YE, rowLock >> r & 1, 0.05f) : lit(0xff3020, (k.mute | s.mute) >> r & 1, 0.05f));
		return;
	}
	auto two = [&](const char* t, uint32_t col) { put(x, t, col, odd ? 0 : 2); };
	switch (page) {
		case P_MAIN: {
			int st = vb * 16 + c;
			bool on = false, half = false;
			const Render& R = base;
			auto h = [&](int v) { return R.drum[v][st].vel; };
			switch (r) {
				case R_KICK: on = h(KICK) > 0.f; break;
				case R_SNARE: on = h(SNARE) > 0.f || h(CLAP) > 0.f || h(RIM) > 0.f, half = on && h(SNARE) < 0.45f && h(CLAP) < 0.45f; break;
				case R_HAT: on = h(CH) > 0.f || h(OH) > 0.f || h(TOM) > 0.f || h(PERC) > 0.f, half = on && h(CH) < 0.4f && h(OH) <= 0.f; break;
				case R_BREAK: on = (s.bGate >> c & 1) && br[s.brk >= 0 ? s.brk : brk].ok && !(k.mute >> R_BREAK & 1), half = c & 3; break;
				case R_BASS: on = R.bass[st].pitch >= 0; break;
				case R_MEL: on = R.mel[st].pitch >= 0; break;
				case R_PADS: on = R.pad[st].pitch[0] >= 0; break;
				default: on = (s.kGate >> c & 1) && kisteNow(s) && !(k.mute >> R_KISTE & 1), half = c & 3; break;
			}
			SN(b, "%d", c + 1);
			bool here = now16 >= 0 && (now16 & 15) == c && (now16 >> 4 == vb || r == R_BREAK || r == R_KISTE);
			put(x, b, here ? WH : on ? dim(ROWC[r], half ? 0.35f : 1.f) : (c & 3) == 0 ? 0x101116 : 0);
			break;
		}
		case P_KISTE: {
			int q = kisteCur();
			if (r < 2) {
				int n = r * 16 + c;
				SN(b, "%d", n + 1);
				uint32_t col = dim(OR, q >= 0 ? 0.14f : 0.03f);
				if (q >= 0) {
					const LoopInfo& L = loop[q];
					if (L.whole) {
						if (dsp->playing && (int) (dsp->kPos * 32.f) == n)
							col = WH;
					} else if ((int) ((float) L.from / (float) (L.all + 1) * 32.f) == n)
						col = OR;
				}
				put(x, b, col);
			} else if (r < 4) {
				SN(b, "%d", i + 1);
				put(x, r == 2 ? b : "", kPad[i] < 0 ? dim(WH, 0.05f) : lit(OR, s.kiste == i, 0.35f), odd ? 0 : 2);
			} else if (r == 4) {
				static const char* const N[8] = {"1 BAR", "2 BARS", "4 BARS", "HALF", "1X", "DOUBLE", "REVERSE", "CLEAR"};
				bool on = i < 3 ? kBars == 1 << i : i < 6 ? k.kSpeed == (i == 3 ? 0.5f : i == 4 ? 1.f : 2.f) : i == 6 && k.kRev;
				two(N[i], lit(OR, on));
			} else if (r == 5) {
				static const char* const N[4] = {"LOW", "MID", "HIGH", "FOLLOW KEY"};
				int z = c / 4;
				put(x, N[z], z < 3 ? lit(OR, !(k.kKill >> z & 1)) : lit(GN, kFollow), c & 3 ? 0 : 4);
			} else {
				int f = (r - 6) * 8 + i;
				if (f == 15)
					two("ALL", lit(OR, kFolder == 15));
				else
					two(f < lib.nFolders && lib.done() ? lib.d[lib.folder[f]].name : "", f < lib.nFolders && lib.done() ? lit(OR, kFolder == f) : 0);
			}
			break;
		}
		case P_BREAK:
			switch (r) {
				case 0: {
					const BrkInfo& B = br[s.brk >= 0 ? s.brk : brk];
					static const uint32_t KC[5] = {0x30343c, 0xe8453c, 0x5aa9ff, 0xe8453c, 0xe9b93f};
					int n = B.ok ? B.l.bars * 16 : 16, st = (c * n) / 16, kd = 0;
					for (int q = 0; q < n / 16 && !kd; q++)
						kd = B.kinds[(st + q) & 63];
					SN(b, "%d", c + 1);
					put(x, b, dsp->playing && dsp->brkStep * 16 / n == c ? WH : B.ok ? dim(KC[kd & 7 ? (kd > 4 ? 4 : kd) : 0], 0.6f) : 0);
					break;
				}
				case 1: {
					static const char* const N[8] = {"LOOP FIX", "ROLL", "SNARE VARY", "REV PATT", "CUT -", "CUT +", "WITH KIT", "CLEAR"};
					bool on = i == 1 ? k.bRoll : i == 2 ? k.bVary : i == 3 ? k.bRevPat : i == 6 ? !k.replace : false;
					two(N[i], lit(0xd9a441, on));
					break;
				}
				case 2: two(RATEN[i], lit(0xa4a8b3, i < 7 && k.bRate == RATEV[i])); break;
				case 3: two(REARN[i], lit(GN, k.bRearr == i)); break;
				case 4: two(GESTN[i], lit(RE, k.bGest >> i & 1)); break;
				case 5: SN(b, "%c", 'A' + i), two(b, br[i].ok ? lit(BL, (s.brk >= 0 ? s.brk : brk) == i, 0.3f) : dim(BL, 0.06f)); break;
				case 6: two(REPN[i], lit(CY, k.bRepeat == i)); break;
				default: two(KITN[i], dim(VI, 0.15f + 0.85f * (float) dsp->kitGlow[i] / 255.f)); break;
			}
			break;
		case P_KIT: {
			static const char* const N[8] = {"", "NEW", "BASIC", ">", "<", "SOLO", "MUTE", "HIT"};
			const KitPar& p = dsp->kit[i];
			uint32_t col = r == 0 ? lit(WH, voice == i, 0.15f) : r == 1 ? dim(VI, 0.35f) : r < 5 ? dim(WH, 0.1f) : r == 5 ? lit(YE, p.solo, 0.12f) : r == 6 ? lit(0xff3020, p.mute, 0.12f) : dim(VI, 0.25f + 0.75f * (float) dsp->kitGlow[i] / 255.f);
			two(r ? N[r] : KITN[i], col);
			break;
		}
		case P_SOUND:
			if (r < 3)
				two(SNDN[r][i], lit(SNDC[r], model[r] == i, sound == r ? 0.25f : 0.12f));
			else if (r == 3) {
				static const char* const N[8] = {"OCT -", "OCT +", "DUCK", "CHORUS", "LO-FI", "COPY", "PASTE", "RESET"};
				int m = X_BASS + sound;
				bool on = i == 0 ? oct[sound] < 0 : i == 1 ? oct[sound] > 0 : i == 2 ? k.duck[m] > 0.f : i == 3 ? k.chorus >> m & 1 : i == 4 ? k.lofi >> m & 1 : false;
				two(N[i], lit(WH, on, 0.1f));
			} else if (r == 4)
				SN(b, "%d", i + 1), two(b, lit(YE, preSel[sound] == i, 0.12f));
			else {
				int d = (7 - r) * 7 + c; // a row up: an octave
				bool root = d % 7 == 0;
				put(x, NOTE_NAMES[wrapi(set.key.root + scaleStep(scaleOf(set), d), 12)], padDown[r][c] ? WH : dim(SNDC[sound], root ? 0.8f : 0.15f));
			}
			break;
		case P_FX:
			switch (r) {
				case 0: two(DJN_[i], lit(k.dj >> i & 1 ? GN : 0x4f9dff, k.dj >> i & 1, 0.35f)); break;
				case 1: two(i == 0 ? "ALL" : i == 7 ? "KICK DRY" : MIXN[i - 1], i == 7 ? lit(WH, k.kickDry, 0.1f) : i == 0 ? lit(WH, k.apply < 0, 0.1f) : lit(MIXC[i - 1], k.apply == i - 1)); break;
				case 2: two(COLN[i], lit(WH, k.color == i, 0.1f)); break;
				case 3: two(HALLN[i], lit(WH, i == 7 ? k.freeze : hallType == i, 0.1f)); break;
				case 4: two(ECHON[i], lit(WH, i == 6 ? k.pingpong : i == 7 ? k.echoTape : echoType == i, 0.1f)); break;
				case 5:
				case 6: {
					const float* v = r == 5 ? k.hall : k.echo;
					if (i == 0)
						two("ALL 0", dim(WH, 0.08f));
					else if (i == 7)
						two("RND", dim(WH, 0.08f));
					else
						SN(b, "%s %d", MIXN[i - 1], (int) (v[i - 1] * 100.f + 0.5f)), two(b, dim(MIXC[i - 1], 0.06f + 0.94f * v[i - 1]));
					break;
				}
				default: SN(b, "%d", i + 1), two(b, lit(0x4f9dff, fxSel == i, 0.15f)); break;
			}
			break;
		case P_SONG:
			switch (r) {
				case 0: {
					static const char* const N[8] = {"BANK A", "BANK B", "BANK C", "BANK D", "PATTERN", "SONG", "LOOP", "DOUBLE IT"};
					two(N[i], lit(i < 4 ? WH : i < 6 ? GN : YE, i < 4 ? bank == i : i == 4 ? !songMode : i == 5 ? songMode : i == 6 && songLoop, 0.12f));
					break;
				}
				case 1:
				case 2: {
					int n = bank * 16 + (r - 1) * 8 + i;
					if (slot[n].used)
						slotName(n, b), two(b, lit(slot[n].part < 6 ? PARTC[slot[n].part] : 0xb0b4c0, cur == n, 0.25f));
					else
						SN(b, "%d", (r - 1) * 8 + i + 1), two(b, 0x050506);
					break;
				}
				case 3: two(i < 6 ? PART_NAMES[i] : i == 6 ? "MAKE SONG" : "FORM", i < 6 ? dim(PARTC[i], 0.5f) : i == 6 ? WH : dim(WH, 0.15f)); break;
				case 4: {
					static const char* const N[8] = {"INSERT", "DELETE", "BARS -", "BARS +", "FILL", "COPY", "CLEAR", "CLEAR ALL"};
					two(N[i], i == 4 ? lit(YE, rows && row[rowSel].fill) : dim(WH, 0.12f));
					break;
				}
				case 5:
				case 6: {
					int n = (r - 5) * 16 + c;
					SN(b, "%d", n + 1);
					int p = n < rows ? slot[row[n].slot].part : 255;
					put(x, b, n >= rows ? 0 : n == rowSel ? (dsp->playing && songMode && (now / 200 & 1) ? WH : p < 6 ? PARTC[p] : WH) : dim(p < 6 ? PARTC[p] : 0xb0b4c0, 0.2f));
					break;
				}
				default: { // IN THIS PART
					static const char* const N[8] = {"ALL", "DRUMS", "BREAK", "BASS", "MELODY", "PADS", "KISTE", "FX"};
					static const uint8_t M[8] = {0, 7, 1 << R_BREAK, 1 << R_BASS, 1 << R_MEL, 1 << R_PADS, 1 << R_KISTE, 0};
					if (i == 7) {
						if (s.fx < 0)
							two("FX -", dim(0x4f9dff, 0.1f));
						else
							SN(b, "FX %d", s.fx + 1), two(b, 0x4f9dff);
					} else
						two(N[i], i == 0 ? lit(WH, !s.mute, 0.1f) : lit(MIXC[i - 1], (s.mute & M[i]) != M[i], 0.06f));
					break;
				}
			}
			break;
		case P_SEEDS: {
			int gs[6];
			groups(gs);
			const Seed& sd = s.seed[gs[0]];
			switch (r) {
				case 0: {
					static const char* const N[8] = {"ALL", "DRUMS", "KICK", "SNARE", "HAT", "BASS", "MELODY", "PADS"};
					static const int G[8] = {7, 6, 0, 1, 2, 3, 4, 5};
					two(N[i], lit(GRPC[i], group == G[i], 0.2f));
					break;
				}
				case 1: two(GENS[i], lit(WH, sd.gen == i, 0.12f)); break;
				case 2: {
					static const char* const N[8] = {"-100", "-10", "-1", "+1", "+10", "+100", "RANDOM", "MUTATE"};
					two(N[i], dim(i < 6 ? WH : TE, i < 6 ? 0.12f : 0.4f));
					break;
				}
				case 3:
				case 4: {
					int n = (r - 3) * 8 + i;
					if (keptOk[n])
						SN(b, "%04d", kept[n].seed), two(b, lit(TE, kept[n].seed == sd.seed && kept[n].gen == sd.gen, 0.25f));
					else
						two("EMPTY", 0x040505);
					break;
				}
				case 5: {
					static const char* const N[8] = {"LOCK", "UNLOCK ALL", "DENS -", "DENS +", "< ROT", "ROT >", "COPY TO", "CLEAR"};
					two(N[i], i == 0 ? lit(YE, seedLock) : i == 6 ? lit(YE, copySeed, 0.1f) : dim(WH, 0.12f));
					break;
				}
				default: {
					int st = (vb & 2) * 16 + (r - 6) * 16 + c;
					bool on = false;
					for (int q = 0; q < (group < 6 ? 1 : group == 6 ? 3 : 6); q++) {
						int g = gs[q];
						on |= g == 0 ? base.drum[KICK][st].vel > 0.f : g == 1 ? base.drum[SNARE][st].vel + base.drum[CLAP][st].vel + base.drum[RIM][st].vel > 0.f : g == 2 ? base.drum[CH][st].vel + base.drum[OH][st].vel + base.drum[TOM][st].vel + base.drum[PERC][st].vel > 0.f : g == 3 ? base.bass[st].pitch >= 0 : g == 4 ? base.mel[st].pitch >= 0 : base.pad[st].pitch[0] >= 0;
					}
					bool lk = s.lock[gs[0]] >> st & 1;
					SN(b, "%d", st + 1);
					put(x, b, now16 == st ? WH : lk ? dim(YE, on ? 1.f : 0.25f) : on ? TE : 0);
					break;
				}
			}
			break;
		}
		case P_STEPS: {
			int st = vb * 16 + c;
			bool here = now16 == st;
			if (!stepMode) {
				float v = base.drum[HH_OF[r]][st].vel;
				put(x, c ? "" : KITN[r], here ? WH : v > 0.f ? dim(st == stepSel && voice == r ? YE : VI, v < 0.45f ? 0.35f : 1.f) : (c & 3) == 0 ? 0x101116 : 0);
			} else {
				int n = rollNote(r);
				bool root = wrapi(n - set.key.root, 12) == 0;
				SN(b, "%s%d", NOTE_NAMES[wrapi(n, 12)], n / 12 - 1);
				put(x, c ? "" : b, here ? WH : noteAt(stepMode, st, n) ? (st == stepSel ? YE : SNDC[stepMode - 1]) : root ? 0x141518 : 0);
			}
			break;
		}
		default: // SAVE
			if (r < 2) {
				int n = r * 8 + i;
				SN(b, "SONG %d", n + 1);
				two(b, slotSel == n ? WH : slotUsed[n] ? dim(GN, 0.4f) : 0x050506);
			} else if (r == 3)
				put(x, c < 8 ? "LOAD" : "SAVE", c < 8 ? (ask == 0 ? WH : dim(BL, 0.5f)) : (ask == 1 ? WH : dim(GN, 0.5f)), c & 7 ? 0 : 8);
			else if (r == 5)
				put(x, "NEW SONG", ask == 2 ? WH : dim(0xff3020, 0.4f), c == 4 ? 8 : 0), x.rgb = c >= 4 && c < 12 ? x.rgb : 0;
			break;
	}
}
void App::leds(uint8_t o[8][20][3]) {
	Cell x;
	for (int r = 0; r < 8; r++)
		for (int c = 0; c < 20; c++) {
			cell(r, c, x);
			o[r][c][0] = (uint8_t) (x.rgb >> 16), o[r][c][1] = (uint8_t) (x.rgb >> 8), o[r][c][2] = (uint8_t) x.rgb;
		}
	if (glowAt && now - glowAt > 160)
		memset(glow, 0, sizeof glow);
}

// ------------------------------------------------------------------------------------------------ pads
void App::go(int p) {
	if (p == page)
		return;
	if (page < P_STEPS)
		back = page;
	hold(false);
	if (p == P_STEPS && page == P_SOUND)
		stepMode = sound + 1;
	page = p, ask = -1, browse = -1, dirty = true;
	kmap = false;
	memset(sub, 0, sizeof sub);
}
/** false: what is held lets go (another page). */
void App::hold(bool on) {
	if (on)
		return;
	Ctl& c = dsp->c;
	c.bRoll = false, c.bRepeat = -1, c.bGest = 0, c.dj = latch;
	for (int t = 0; t < 3; t++)
		dsp->push(CM_OFF, t, -1);
	memset(padDown, 0, sizeof padDown);
}
void App::pickSlot(int i, bool jumpTo) {
	if (!slot[i].used) { // a new pattern
		pushUndo(-1);
		slot[i] = S();
		slot[i].part = 255, slot[i].num = 1;
		memset(slot[i].lock, 0, sizeof slot[i].lock);
		cur = i;
		newAll();
		say("NEW PATTERN %c%d", 'A' + i / 16, i % 16 + 1);
		return;
	}
	(void) jumpTo;
	if (songMode)
		songMode = false, say("PATTERN");
	cur = i;
	if (S().fx >= 0)
		fxPreset(S().fx);
	autoSpeed();
	touch();
}
void App::mutate(int g) {
	Slot& s = S();
	uint64_t was = s.lock[g], keepIt = 0;
	for (int i = 0; i < LEN; i++)
		if (rng.uni() > 0.3f)
			keepIt |= 1ull << i;
	s.lock[g] |= keepIt;
	s.seed[g].seed = (uint16_t) rng.below(10000);
	rollGroup(s, g);
	s.lock[g] = was;
}
void App::pad(int r, int c, bool down) {
	if (r < 0 || r > 7 || c < 0 || c > 19)
		return;
	dirty = true;
	if (down && shift)
		shiftUsed = true, map = false;
	if (down)
		kmap = false;
	if (c >= 16) {
		if (!down)
			return;
		if (c == 19)
			go(r);
		else if (c == 16)
			glow[r] = 1, glowAt = now, newRow(r);
		else if (c == 17) {
			rowLock ^= (uint8_t) (1u << r);
			say("%s %s", ROWN[r], rowLock >> r & 1 ? "LOCKED" : "FREE");
		} else {
			uint8_t& m = dsp->c.mute;
			if (S().mute >> r & 1) // the pattern's own mute
				S().mute &= (uint8_t) ~(1u << r), m &= (uint8_t) ~(1u << r), touch();
			else
				m ^= (uint8_t) (1u << r);
			say("%s %s", ROWN[r], m >> r & 1 ? "MUTED" : "ON");
		}
		return;
	}
	padHit(r, c, down);
}
void App::padHit(int r, int c, bool down) {
	bool was = padDown[r][c];
	padDown[r][c] = down;
	int i = c / 2;
	Slot& s = S();
	Ctl& k = dsp->c;
	switch (page) { // what is held first: these want the release too
		case P_BREAK:
			if (r == 1 && i == 1) {
				k.bRoll = down;
				return;
			}
			if (r == 4) {
				k.bGest = (uint8_t) (down ? k.bGest | 1u << i : k.bGest & ~(1u << i));
				return;
			}
			if (r == 6) {
				if (down)
					k.bRepeat = (int8_t) i;
				else if (k.bRepeat == i)
					k.bRepeat = -1;
				return;
			}
			break;
		case P_FX:
			if (r == 0) {
				uint8_t b = (uint8_t) (1u << i);
				if (down && holdKey)
					latch ^= b, k.dj = (uint8_t) (latch & b ? k.dj | b : k.dj & ~b);
				else if (down)
					k.dj |= b;
				else if (!(latch & b))
					k.dj &= (uint8_t) ~b;
				return;
			}
			break;
		case P_SOUND:
			if (r >= 5) {
				int t = sound, n = (t == 0 ? 36 : 48) + set.key.root - (set.key.root > 6 ? 12 : 0) + 12 * oct[t] + scaleStep(scaleOf(set), (7 - r) * 7 + c);
				if (down)
					dsp->push(CM_NOTE, t, n, 0.8f);
				else if (was) {
					if (t == 2)
						dsp->push(CM_OFF, 2, n);
					else {
						bool other = false;
						for (auto& q : padDown)
							for (int z = 0; z < 16; z++)
								other |= q[z];
						if (!other)
							dsp->push(CM_OFF, t, -1);
					}
				}
				return;
			}
			break;
		default: break;
	}
	if (!down)
		return;
	switch (page) {
		case P_MAIN: toggle(r, vb * 16 + c); break;
		case P_KISTE: {
			int q = kisteCur();
			if (r < 2) {
				if (q >= 0 && !loop[q].whole)
					kisteSpot((uint32_t) ((float) loop[q].all * (float) (r * 16 + c) / 32.f));
				else if (q >= 0)
					k.kOffset = (float) (r * 16 + c) / 32.f, say("START %d/32", r * 16 + c + 1);
			} else if (r < 4) {
				if (shift && kPad[i] >= 0) {
					if (kPad[i] == kCur)
						kCur = -1;
					kPad[i] = -1;
					for (Slot& z : slot)
						if (z.kiste == i)
							z.kiste = -1;
					say("PAD %d EMPTY", i + 1), touch();
				} else
					kistePad(i);
			} else if (r == 4) {
				if (i < 3)
					setBars(1 << i);
				else if (i < 6)
					k.kSpeed = i == 3 ? 0.5f : i == 4 ? 1.f : 2.f;
				else if (i == 6)
					k.kRev = !k.kRev;
				else {
					k.kFilter = 0.f, k.kLow = k.kMid = k.kHigh = 1.f, k.kDrive = k.kVinyl = k.kPitch = k.kOffset = 0.f, k.kKill = 0, k.kRev = k.kSlice = false, kFollow = false;
					autoSpeed();
					say("KISTE CLEARED");
				}
			} else if (r == 5) {
				if (c < 12)
					k.kKill ^= (uint8_t) (1u << (c / 4));
				else {
					kFollow = !kFollow;
					if (!kFollow)
						k.kPitch = 0.f, k.kSlice = false;
					autoSpeed();
					say("FOLLOW KEY %s", kFollow ? "ON" : "OFF");
				}
			} else {
				int f = (r - 6) * 8 + i;
				if (f == 15 || (lib.done() && f < lib.nFolders)) {
					kFolder = f, kFile = -1, browse = -1;
					if (kNext >= 0) // the one waiting is from elsewhere
						kNext = -1;
					preload();
					say("%s", f == 15 ? "ALL FOLDERS" : lib.d[lib.folder[f]].name);
				}
			}
			break;
		}
		case P_BREAK:
			switch (r) {
				case 0: {
					const BrkInfo& B = br[s.brk >= 0 ? s.brk : brk];
					if (stale)
						stale = false, prepare();
					if (B.ok) {
						if (!dsp->playing && dsp->next)
							dsp->cur = dsp->next, dsp->next = nullptr;
						dsp->push(CM_CHOP, 0, 0, (float) (c * B.l.bars));
					}
					break;
				}
				case 1:
					if (i == 0) { // the loop's bars were guessed wrong: 1 2 4
						BrkInfo& B = br[brk];
						if (B.ok)
							B.l.bars = B.l.bars >= 4 ? 1 : B.l.bars * 2, kindsOf(B.l, B.kinds), touch(), say("%d BARS", B.l.bars);
					} else if (i == 2)
						k.bVary = !k.bVary;
					else if (i == 3)
						k.bRevPat = !k.bRevPat;
					else if (i == 4 || i == 5)
						k.bCut = clampf(k.bCut + (i == 4 ? -0.1f : 0.1f), 0.f, 1.f), say("AUTO-CUT %d", (int) (k.bCut * 100.f + 0.5f));
					else if (i == 6)
						k.replace = !k.replace, say(k.replace ? "ONLY THE BREAK" : "BREAK WITH KIT");
					else {
						k.bPitch = k.bStutter = k.bShuffle = k.bCut = k.bMorph = k.bPunch = k.bFilter = k.bDrive = k.bA = 0.f, k.bDecay = k.bB = 1.f, k.bRate = 1.f, k.bRearr = -1, k.bVary = k.bRevPat = false;
						s.bGate = 0xffff;
						say("BREAK CLEARED"), touch();
					}
					break;
				case 2:
					if (i < 7)
						k.bRate = RATEV[i];
					else
						k.bRate = 1.f, k.bRearr = -1;
					break;
				case 3: k.bRearr = (int8_t) (k.bRearr == i ? -1 : i); break;
				case 5:
					if (shift)
						br[i].ok = false, touch(), say("BREAK %c EMPTY", 'A' + i);
					else
						setBreak(i);
					break;
				default: dsp->push(CM_HIT, i, 0, 0.9f); break;
			}
			break;
		case P_KIT: {
			KitPar& p = dsp->kit[i];
			if (r)
				voice = i;
			switch (r) {
				case 0: voice = i; break;
				case 1: newSample(i); break;
				case 2: basic(i); break;
				case 3: stepSample(i, 1); break;
				case 4: stepSample(i, -1); break;
				case 5: p.solo = !p.solo; break;
				case 6: p.mute = !p.mute; break;
				default: dsp->push(CM_HIT, i, 0, 0.9f); break;
			}
			break;
		}
		case P_SOUND:
			if (r < 3)
				sound = r, setModel(r, i), say("%s", SNDN[r][i]);
			else if (r == 3) {
				int m = X_BASS + sound;
				switch (i) {
					case 0:
					case 1: oct[sound] = (int8_t) clampi(oct[sound] + (i ? 1 : -1), -2, 2), touch(), say("OCTAVE %+d", oct[sound]); break;
					case 2: k.duck[m] = k.duck[m] > 0.f ? 0.f : 0.5f; break;
					case 3: k.chorus ^= (uint8_t) (1u << m); break;
					case 4: k.lofi ^= (uint8_t) (1u << m); break;
					case 5: sndClip = {true, model[sound], bas, fun[sound]}, sndClipT = sound, say("SOUND COPIED"); break;
					case 6:
						if (sndClipT == sound)
							model[sound] = sndClip.model, (sound == 0 ? (void) (bas = sndClip.b, fun[0] = sndClip.f) : (void) (fun[sound] = sndClip.f)), sendSound(sound), say("PASTED");
						else
							say(sndClipT < 0 ? "NOTHING COPIED" : "OF ANOTHER TRACK");
						break;
					default: setModel(sound, model[sound]), say("AS IT WAS"); break;
				}
			} else if (shift)
				pre[sound][i] = {true, model[sound], bas, fun[sound]}, preSel[sound] = (int8_t) i, say("STORED ON %d", i + 1);
			else {
				const SoundPre& p = pre[sound][i];
				model[sound] = p.model;
				if (sound == 0)
					bas = p.b;
				fun[sound] = p.f;
				sendSound(sound);
				preSel[sound] = (int8_t) i, say("PRESET %d", i + 1);
			}
			break;
		case P_FX:
			switch (r) {
				case 1:
					if (i == 7)
						k.kickDry = !k.kickDry;
					else
						k.apply = (int8_t) (i - 1);
					break;
				case 2: setColor(i); break;
				case 3: setHall(i); break;
				case 4: setEcho(i); break;
				case 5:
				case 6: {
					float* v = r == 5 ? k.hall : k.echo;
					if (i == 0)
						for (int q = 0; q < NUM_MIX; q++)
							v[q] = 0.f;
					else if (i == 7)
						for (int q = 0; q < NUM_MIX; q++)
							v[q] = q == X_BASS ? 0.f : 0.7f * rng.uni() * rng.uni();
					else {
						float& w = v[i - 1];
						w = shift ? 0.f : w > 0.88f ? 0.f : clampf((float) ((int) (w * 5.f + 0.01f) + 1) * 0.2f, 0.f, 1.f);
						say("%s %s %d", MIXN[i - 1], r == 5 ? "HALL" : "ECHO", (int) (w * 100.f + 0.5f));
					}
					break;
				}
				case 7:
					if (shift)
						fxStore(i), say("FX STORED ON %d", i + 1);
					else
						fxPreset(i), say("FX %d", i + 1);
					break;
				default: break;
			}
			break;
		case P_SONG:
			switch (r) {
				case 0:
					if (i < 4)
						bank = i;
					else if (i == 4)
						songMode = false, touch(), say("PATTERN LOOPS");
					else if (i == 5) {
						if (!rows)
							makeSong();
						songMode = true;
						if (dsp->playing)
							startSong();
						say("SONG");
					} else if (i == 6)
						songLoop = !songLoop, say("ROW LOOP %s", songLoop ? "ON" : "OFF");
					else {
						int n = freeSlot(cur + 1);
						if (n < 0)
							say("NO FREE PATTERN");
						else {
							slot[n] = S();
							for (int q = 0; q < SLOTS; q++)
								if (q != n && slot[q].used && slot[q].part == slot[n].part && slot[q].num >= slot[n].num)
									slot[n].num = (uint8_t) (slot[q].num + 1);
							cur = n, bank = n / 16, touch();
							char b[16];
							say("COPIED TO %s", slotName(n, b));
						}
					}
					break;
				case 1:
				case 2: {
					int n = bank * 16 + (r - 1) * 8 + i;
					if (shift) {
						if (n == cur) {
							say("IT IS PLAYING");
							break;
						}
						slot[n].used = 0;
						int w = 0; // its rows go too
						for (int q = 0; q < rows; q++)
							if (row[q].slot != n)
								row[w++] = row[q];
						rows = w, rowSel = clampi(rowSel, 0, rows ? rows - 1 : 0);
						say("DELETED");
					} else
						pickSlot(n, true);
					break;
				}
				case 3:
					if (i < 6) {
						int n = addPart(i, true);
						if (n >= 0) {
							if (!songMode)
								cur = n, touch();
							bank = n / 16;
							char b[16];
							say("%s", slotName(n, b));
						}
					} else if (i == 6)
						makeSong();
					else
						loadForm(form + 1), say("FORM %s", FORMS[form].name);
					break;
				case 4:
					switch (i) {
						case 0:
						case 5:
							if (rows < ROWS) {
								int at = rows ? rowSel + 1 : 0;
								SongRow w = {(int8_t) cur, 8, 1};
								if (i == 5 && rows)
									w = row[rowSel];
								for (int q = rows; q > at; q--)
									row[q] = row[q - 1];
								row[at] = w, rows++, rowSel = at;
							}
							break;
						case 1:
							if (rows) {
								for (int q = rowSel; q < rows - 1; q++)
									row[q] = row[q + 1];
								rows--, rowSel = clampi(rowSel, 0, rows ? rows - 1 : 0);
								if (!rows)
									songMode = false, touch();
							}
							break;
						case 2:
						case 3:
							if (rows) {
								uint8_t& w = row[rowSel].bars;
								w = (uint8_t) clampi(i == 3 ? (w < 2 ? w + 1 : w < 4 ? 4 : w + 4) : (w > 4 ? w - 4 : w > 2 ? 2 : 1), 1, 32);
								say("%d BARS", w);
							}
							break;
						case 4:
							if (rows)
								row[rowSel].fill ^= 1;
							break;
						case 6:
							if (rows)
								row[rowSel].bars = 4, row[rowSel].fill = 0;
							break;
						default: rows = 0, rowSel = 0, songMode = false, touch(), say("SONG EMPTY"); break;
					}
					if (songMode)
						stale = true;
					break;
				case 5:
				case 6: {
					int n = (r - 5) * 16 + c;
					if (n < rows) {
						if (songMode && dsp->playing)
							jump = n, say("NEXT: ROW %d", n + 1);
						else {
							rowSel = n, cur = row[n].slot, touch();
						}
					}
					break;
				}
				default: {
					static const uint8_t M[7] = {0, 7, 1 << R_BREAK, 1 << R_BASS, 1 << R_MEL, 1 << R_PADS, 1 << R_KISTE};
					if (i == 0)
						s.mute = 0;
					else if (i < 7)
						s.mute = (uint8_t) ((s.mute & M[i]) == M[i] ? s.mute & ~M[i] : s.mute | M[i]);
					else {
						s.fx = (int8_t) (s.fx >= 7 ? -1 : s.fx + 1);
						if (s.fx >= 0)
							fxPreset(s.fx);
					}
					touch();
					break;
				}
			}
			break;
		case P_SEEDS: {
			int gs[6], n = groups(gs);
			switch (r) {
				case 0: {
					static const int G[8] = {7, 6, 0, 1, 2, 3, 4, 5};
					int to = G[i];
					if (copySeed) { // the seed goes there
						copySeed = false;
						pushUndo(-1);
						Seed sd = s.seed[gs[0]];
						group = to;
						n = groups(gs);
						for (int q = 0; q < n; q++)
							s.seed[gs[q]] = sd, rollGroup(s, gs[q]);
						say("SEED COPIED");
					} else
						group = to;
					break;
				}
				case 1:
					pushUndo(-1);
					for (int q = 0; q < n; q++)
						s.seed[gs[q]].gen = (uint8_t) i, rollGroup(s, gs[q]);
					say("%s", GENS[i]);
					break;
				case 2: {
					static const int D[6] = {-100, -10, -1, 1, 10, 100};
					pushUndo(i < 6 ? 120 : -1);
					int one = rng.below(10000);
					for (int q = 0; q < n; q++) {
						if (i == 7)
							mutate(gs[q]);
						else {
							uint16_t& w = s.seed[gs[q]].seed;
							w = (uint16_t) (i == 6 ? one : wrapi(w + D[i], 10000));
							rollGroup(s, gs[q]);
						}
					}
					say("SEED %04d", s.seed[gs[0]].seed);
					break;
				}
				case 3:
				case 4: {
					int q = (r - 3) * 8 + i;
					if (shift)
						keptOk[q] = 0;
					else if (keptOk[q]) {
						pushUndo(-1);
						for (int z = 0; z < n; z++)
							s.seed[gs[z]] = kept[q], rollGroup(s, gs[z]);
						say("SEED %04d", kept[q].seed);
					} else
						kept[q] = s.seed[gs[0]], kept[q].style = (uint8_t) set.style, keptGroup[q] = (uint8_t) gs[0], keptOk[q] = 1, say("SEED KEPT");
					break;
				}
				case 5:
					if (i == 0)
						seedLock = !seedLock, say(seedLock ? "PADS LOCK STEPS" : "PADS SET STEPS");
					else if (i == 6)
						copySeed = !copySeed, say("COPY: PICK A TRACK");
					else {
						pushUndo(i == 1 || i == 7 ? -1 : 121);
						for (int q = 0; q < n; q++) {
							int g = gs[q];
							Seed& sd = s.seed[g];
							if (i == 1)
								s.lock[g] = 0;
							else if (i < 4)
								sd.p[0] = (uint8_t) clampi(sd.p[0] + (i == 2 ? -10 : 10), 0, 100), rollGroup(s, g);
							else if (i < 6)
								sd.p[7] = (uint8_t) wrapi(sd.p[7] + (i == 4 ? -1 : 1), 16), rollGroup(s, g);
							else {
								s.lock[g] = 0;
								bake(g < 3 ? T_DRUMS : g == 3 ? T_BASS : g == 4 ? T_MEL : T_PAD);
								for (int z = 0; z < LEN; z++) {
									if (g == 0)
										s.p.drum[KICK][z] = Hit();
									else if (g == 1)
										s.p.drum[SNARE][z] = s.p.drum[CLAP][z] = s.p.drum[RIM][z] = Hit();
									else if (g == 2)
										s.p.drum[CH][z] = s.p.drum[OH][z] = s.p.drum[TOM][z] = s.p.drum[PERC][z] = Hit();
									else if (g == 3)
										s.p.bass[z] = Note();
									else if (g == 4)
										s.p.mel[z] = Note();
									else
										s.p.pad[z] = PadEv();
								}
								touch();
							}
						}
						if (i == 1)
							say("ALL STEPS FREE");
						else if (i < 4)
							say("DENSITY %d", s.seed[gs[0]].p[0]);
					}
					break;
				default: {
					int st = (vb & 2) * 16 + (r - 6) * 16 + c;
					if (seedLock)
						for (int q = 0; q < n; q++)
							s.lock[gs[q]] ^= 1ull << st;
					else if (n == 1) {
						static const int RW[6] = {R_KICK, R_SNARE, R_HAT, R_BASS, R_MEL, R_PADS};
						toggle(RW[gs[0]], st);
					}
					break;
				}
			}
			break;
		}
		case P_STEPS: {
			int st = vb * 16 + c;
			if (!stepMode) {
				bool on = base.drum[HH_OF[r]][st].vel > 0.f;
				voice = r;
				if (shift && on) {
					stepSel = st, say("STEP %d", c + 1);
					break;
				}
				toggle(100 + HH_OF[r], st);
			} else {
				int n = rollNote(r), t = stepMode;
				bool on = noteAt(t, st, n);
				stepSel = st;
				if (shift && on) {
					say("STEP %d", c + 1);
					break;
				}
				pushUndo(130);
				bake(t == 1 ? T_BASS : t == 2 ? T_MEL : T_PAD);
				if (t < 3) {
					Note& z = (t == 1 ? s.p.bass : s.p.mel)[st];
					if (on)
						z = Note();
					else {
						if (z.pitch < 0)
							z = Note(), z.len = t == 1 ? 2.f : 1.f;
						z.pitch = (int8_t) n;
						if (!dsp->playing)
							dsp->push(CM_NOTE, t - 1, n, 0.8f);
					}
				} else {
					PadEv& e = s.p.pad[st];
					int f = -1, m = 0;
					for (int q = 0; q < PAD_VOICES; q++)
						if (e.pitch[q] == n)
							f = q;
						else if (e.pitch[q] >= 0)
							m++;
					if (f >= 0) {
						for (int q = f; q < PAD_VOICES - 1; q++)
							e.pitch[q] = e.pitch[q + 1];
						e.pitch[PAD_VOICES - 1] = -1;
					} else if (m < PAD_VOICES) {
						if (!m)
							e = PadEv();
						e.pitch[m] = (int8_t) n;
					}
				}
				touch();
			}
			break;
		}
		default: // SAVE
			if (r < 2)
				slotSel = r * 8 + i, ask = -1;
			else if (r == 3)
				key(c < 8 ? KEY_A : KEY_B, true);
			else if (r == 5 && c >= 4 && c < 12) {
				if (ask != 2 || now - askAt > 4000)
					ask = 2, askAt = now, say("AGAIN: ALL IS CLEARED");
				else {
					ask = -1;
					play(false);
					int st = set.style;
					defaults();
					setStyle(st);
					say("NEW SONG");
				}
			}
			break;
	}
}

// ------------------------------------------------------------------------------------------------ keys, buttons, encoder
void App::key(int kx, bool down) {
	if (!down)
		return;
	dirty = true;
	kmap = false;
	if (shift)
		shiftUsed = true, map = false;
	if (kx == KEY_PLAY) {
		play(!dsp->playing);
		return;
	}
	int gs[6], n = groups(gs);
	Slot& s = S();
	int lr = kx == KEY_L ? -1 : kx == KEY_R ? 1 : 0;
	switch (page) {
		case P_MAIN:
			if (kx == KEY_A)
				newAll();
			else if (kx == KEY_B)
				lockChords = !lockChords, say(lockChords ? "CHORDS LOCKED" : "CHORDS FREE");
			else
				vb = wrapi(vb + lr, BARS), say("BAR %d", vb + 1);
			break;
		case P_KISTE:
			if (kx == KEY_A)
				kisteNext();
			else if (kx == KEY_B) { // the next loop in this song
				int q = kisteCur();
				if (q >= 0 && !loop[q].whole)
					kisteSpot(loop[q].from + loop[q].t.start + loop[q].l.n), say("NEXT LOOP");
				else
					kisteNext();
			} else if (lr < 0)
				kisteBack();
			else
				keep(-1);
			break;
		case P_BREAK:
			if (kx == KEY_A)
				nextBreak(1);
			else if (kx == KEY_B)
				dsp->c.bSeed = rng.next() | 1u, say("NEW DICE");
			else if (lr < 0)
				nextBreak(-1);
			else
				startPrint();
			break;
		case P_KIT:
			if (kx == KEY_A)
				rndKit();
			else if (kx == KEY_B)
				loadKit(kitNo), say("KIT AS IT WAS");
			else {
				char b[24];
				loadKit(kitNo + lr), say("%s", kitName(b));
			}
			break;
		case P_SOUND:
			if (kx == KEY_A) {
				setModel(sound, rng.below(8));
				for (int q = 0; q < 12; q++) { // a new sound: the model, shaken a little
					float lo, hi;
					bool lg;
					const char* nm;
					if (float* v = sndPar(sound, q, lo, hi, lg, nm)) {
						float a = rng.range(-0.18f, 0.18f);
						*v = lg ? clampf(*v * std::exp2(a * 5.f), lo, hi) : clampf(*v + a * (hi - lo), lo, hi);
					}
				}
				sendSound(sound), say("NEW: %s", SNDN[sound][model[sound]]);
			} else if (kx == KEY_B)
				setModel(sound, model[sound]), say("AS IT WAS");
			else
				setModel(sound, wrapi(model[sound] + lr, 8)), say("%s", SNDN[sound][model[sound]]);
			break;
		case P_FX:
			if (kx == KEY_A)
				holdKey = !holdKey, say(holdKey ? "PADS HOLD" : "PADS LET GO");
			else if (kx == KEY_B) {
				latch = 0, dsp->c.dj = 0, dsp->c.freeze = false, dsp->c.djFilter = 0.f;
				setColor(C_OFF), setHall(0), setEcho(0), say("ALL FX OFF");
			} else
				fxPreset(wrapi(fxSel + lr, 8)), say("FX %d", fxSel + 1);
			break;
		case P_SONG:
			if (kx == KEY_A)
				makeSong();
			else if (kx == KEY_B) {
				if (!rows)
					makeSong();
				songMode = true, play(true), say("SONG FROM ROW %d", rowSel + 1);
			} else if (rows) {
				int q = clampi(rowSel + lr, 0, rows - 1);
				if (songMode && dsp->playing)
					jump = q, say("NEXT: ROW %d", q + 1);
				else
					rowSel = q, cur = row[q].slot, touch();
			}
			break;
		case P_SEEDS:
			if (kx == KEY_B) {
				for (int q = 0; q < 16; q++)
					if (!keptOk[q]) {
						kept[q] = s.seed[gs[0]], keptOk[q] = 1, keptGroup[q] = (uint8_t) gs[0], say("SEED %04d KEPT", kept[q].seed);
						return;
					}
				say("ALL 16 ARE TAKEN");
				break;
			}
			pushUndo(kx == KEY_A ? -1 : 120);
			{
				int one = rng.below(10000);
				for (int q = 0; q < n; q++) {
					uint16_t& w = s.seed[gs[q]].seed;
					w = (uint16_t) (lr ? wrapi(w + lr, 10000) : one);
					rollGroup(s, gs[q]);
				}
				say("SEED %04d", s.seed[gs[0]].seed);
			}
			break;
		case P_STEPS:
			if (kx == KEY_A)
				stepMode = 0, say("DRUMS");
			else if (kx == KEY_B)
				stepMode = stepMode >= 3 || !stepMode ? 1 : stepMode + 1, rollLo = 0, say("%s", MIXN[1 + stepMode]);
			else
				vb = wrapi(vb + lr, BARS), say("BAR %d", vb + 1);
			break;
		default:
			if (lr) {
				slotSel = wrapi(slotSel + lr, 16), ask = -1;
				break;
			}
			if (kx == KEY_A) {
				if (!slotUsed[slotSel])
					say("NOTHING IN %d", slotSel + 1);
				else if (ask != 0 || now - askAt > 4000)
					ask = 0, askAt = now, say("AGAIN TO LOAD %d", slotSel + 1);
				else
					ask = -1, loadSong(slotSel);
			} else if (slotUsed[slotSel] && (ask != 1 || now - askAt > 4000))
				ask = 1, askAt = now, say("AGAIN TO OVERWRITE");
			else
				ask = -1, save(slotSel);
			break;
	}
}
void App::button(int b, bool down) {
	dirty = true;
	if (b == B_SHIFT) {
		shift = down, shiftUsed = false, shiftAt = now, map = false;
		return;
	}
	if (!down)
		return;
	kmap = false;
	bool sh = shift;
	if (shift)
		shiftUsed = true, map = false;
	switch (b) {
		case B_FILL: undo(); break;
		case B_PATT: go(page == P_SONG ? back : P_SONG); break;
		case B_SAVE: go(page == P_SAVE ? back : P_SAVE); break;
		case B_COPY:
			if (!sh)
				clip = S(), clipOk = true, say("PATTERN COPIED");
			else if (clipOk) {
				pushUndo(-1);
				uint8_t part = S().part, num = S().num;
				S() = clip, S().part = part, S().num = num;
				touch(), say("PASTED");
			} else
				say("NOTHING COPIED");
			break;
		default: go(page == P_STEPS ? back : P_STEPS); break;
	}
}
void App::pushed(bool down) {
	dirty = true;
	if (down) {
		pushIs = true, pushTurned = false, pushAt = now;
		return;
	}
	bool longer = kmap || pushTurned;
	pushIs = false, kmap = false;
	if (longer)
		return;
	switch (page) {
		case P_MAIN:
			if (styleSel != set.style)
				setStyle(styleSel);
			else
				newAll();
			break;
		case P_KISTE:
			if (browse >= 0 && browse < lib.n[KD_KISTE]) {
				int s = freeLoop();
				if (s >= 0)
					addJob(1, s, 1, lib.of[KD_KISTE][browse], ~0u), say("LOADING");
				browse = -1;
			} else
				kisteNext();
			break;
		case P_BREAK:
			if (browse >= 0 && browse < lib.n[KD_BREAK])
				loadBreak(brk, lib.of[KD_BREAK][browse]), browse = -1, say("LOADING");
			else
				nextBreak(1);
			break;
		case P_KIT: dsp->push(CM_HIT, voice, 0, 0.9f); break;
		case P_SOUND:
			for (int i = 0; i < 8; i++)
				if (preSel[sound] == i) {
					pre[sound][i] = {true, model[sound], bas, fun[sound]}, say("STORED ON %d", i + 1);
					return;
				}
			say("SHIFT + PRESET STORES");
			break;
		case P_FX: fxStore(fxSel), say("FX STORED ON %d", fxSel + 1); break;
		case P_SONG:
			if (rows) {
				if (songMode && dsp->playing)
					jump = rowSel, say("AGAIN: ROW %d", rowSel + 1);
				else
					songMode = true, play(true);
			}
			break;
		case P_SEEDS: key(KEY_B, true); break;
		case P_STEPS: toggle(stepMode ? (stepMode == 1 ? R_BASS : stepMode == 2 ? R_MEL : R_PADS) : 100 + HH_OF[voice], stepSel); break;
		default: key(slotUsed[slotSel] ? KEY_A : KEY_B, true); break;
	}
}
void App::encoder(int d) {
	if (!d)
		return;
	dirty = true;
	if (pushIs)
		pushTurned = true;
	d = clampi(d, -4, 4);
	switch (page) {
		case P_MAIN: styleSel = wrapi(styleSel + d, NUM_STYLES); break;
		case P_KISTE:
		case P_BREAK: {
			int kd = page == P_KISTE ? KD_KISTE : KD_BREAK, n = lib.done() ? lib.n[kd] : 0;
			if (!n) {
				say(lib.done() ? (kd == KD_KISTE ? "NO WAV IN MUSIC OR LOOPS" : "NO BREAKS ON THE CARD") : "READING THE CARD");
				break;
			}
			int top = page == P_KISTE && kFolder < 15 && kFolder < lib.nFolders ? lib.folder[kFolder] : -1;
			if (browse < 0) {
				int f = page == P_KISTE ? (kisteCur() >= 0 ? loop[kisteCur()].file : -1) : br[brk].file;
				browse = 0;
				for (int i = 0; i < n; i++)
					if (lib.of[kd][i] == f)
						browse = i;
			}
			for (int st = d > 0 ? 1 : -1, m = std::abs(d); m > 0; m--)
				for (int g = 0; g < n; g++) {
					browse = wrapi(browse + st, n);
					if (top < 0 || lib.below(lib.f[lib.of[kd][browse]].dir, top))
						break;
				}
			break;
		}
		case P_KIT: stepSample(voice, d); break;
		case P_SOUND: setModel(sound, wrapi(model[sound] + (d > 0 ? 1 : -1), 8)), say("%s", SNDN[sound][model[sound]]); break;
		case P_FX: fxPreset(wrapi(fxSel + (d > 0 ? 1 : -1), 8)), say("FX %d", fxSel + 1); break;
		case P_SONG: key(d > 0 ? KEY_R : KEY_L, true); break;
		case P_SEEDS: key(d > 0 ? KEY_R : KEY_L, true); break;
		case P_STEPS:
			if (stepMode)
				rollLo = clampi(rollLo + d, -14, 14);
			else
				vb = wrapi(vb + (d > 0 ? 1 : -1), BARS);
			break;
		default: slotSel = wrapi(slotSel + d, 16), ask = -1; break;
	}
}

// ------------------------------------------------------------------------------------------------ knobs
void App::par(int kn, int d, char* nm, char* vl) {
	Ctl& k = dsp->c;
	Slot& s = S();
	int gs[6], ng = groups(gs);
	auto name = [&](const char* n) { snprintf(nm, 12, "%s", n); };
	// 0..1 (or lo..hi), shown 0..100
	auto pc = [&](const char* n, float& v, float lo = 0.f, float hi = 1.f) {
		name(n);
		if (d)
			v = clampf(v + (float) d * 0.01f * (hi - lo), lo, hi);
		if (lo < 0.f && std::fabs(v) < 0.004f * (hi - lo))
			v = 0.f;
		SN(vl, lo < 0.f ? "%+d" : "%d", (int) std::lround(100.f * (lo < 0.f ? 2.f * v / (hi - lo) : (v - lo) / (hi - lo))));
	};
	// a few choices: three steps of the knob each
	auto ch = [&](const char* n, int v, int lo, int hi, bool wrap = false) {
		name(n);
		if (d) {
			if ((sub[kn] > 0) != (d > 0))
				sub[kn] = 0;
			int a = sub[kn] + clampi(d, -3, 3), q = a / 3;
			sub[kn] = (int8_t) (a - 3 * q);
			v = wrap ? lo + wrapi(v + q - lo, hi - lo + 1) : clampi(v + q, lo, hi);
		}
		SN(vl, "%d", v);
		return v;
	};
	auto none_ = [&] { name("-"), vl[0] = 0; };
	auto mix = [&](int m) { pc(MIXN[m], k.level[m]); };
	vl[0] = 0;
	if (kn == 0) {
		pc("VOLUME", k.master);
		return;
	}
	if (kn == 1) {
		name("TEMPO");
		if (d) {
			pushUndo(102);
			k.bpm = clampf(std::round(k.bpm + (float) d), 40.f, 240.f);
			autoSpeed();
		}
		SN(vl, "%d", (int) (k.bpm + 0.5f));
		return;
	}
	auto key_ = [&] {
		int now_ = set.key.root + (set.key.minor ? 0 : 12), v = ch("KEY", now_, 0, 23, true);
		if (v != now_)
			setKey(v), autoSpeed();
		keyName(set.key, vl, 12);
	};
	auto swing = [&] {
		name("SWING");
		if (d)
			pushUndo(103), k.swing = clampf(k.swing + (float) d * 0.005f, 0.5f, 0.75f);
		SN(vl, "%d%%", (int) (k.swing * 100.f + 0.5f));
	};
	switch (page) {
		case P_MAIN:
			switch (kn) {
				case 2: swing(); break;
				case 3: key_(); break;
				case 4: {
					int v = s.seed[gs[0]].seed;
					name("SEED");
					if (d) {
						pushUndo(120);
						for (int q = 0; q < ng; q++)
							s.seed[gs[q]].seed = (uint16_t) wrapi(v + d, 10000), rollGroup(s, gs[q]);
					}
					SN(vl, "%04d", s.seed[gs[0]].seed);
					break;
				}
				case 5: case 7: case 8: case 9: {
					int t = kn == 5 ? T_DRUMS : kn == 7 ? T_BASS : kn == 8 ? T_MEL : T_PAD, m = kn == 5 ? X_DRUMS : X_BASS + kn - 7;
					if (shift) {
						mix(m);
						break;
					}
					pc(MIXN[m], knobs.dens[t]);
					if (d) {
						if (s.p.edited[t])
							SN(vl, "BY HAND");
						touch();
					}
					break;
				}
				case 6: mix(X_BREAK); break;
				case 10: mix(X_KISTE); break;
				case 11: {
					int g = ch("GENERATOR", s.seed[gs[0]].gen, 0, 7, true);
					if (g != s.seed[gs[0]].gen) {
						pushUndo(122);
						for (int q = 0; q < ng; q++)
							s.seed[gs[q]].gen = (uint8_t) g, rollGroup(s, gs[q]);
					}
					SN(vl, "%s", GENS[g]);
					break;
				}
				case 12:
					pc("VARY", knobs.cut[T_MEL]);
					if (d)
						knobs.cut[T_DRUMS] = knobs.cut[T_MEL] * 0.7f, knobs.cut[T_PAD] = knobs.cut[T_MEL], touch();
					break;
				case 13: pc("FILTER", k.djFilter, -1.f, 1.f); break;
				default: pc("REVERB", k.hallAmt), k.hallOn |= d > 0; break;
			}
			break;
		case P_KISTE:
			switch (kn) {
				case 2: { // a beat on or back, SHIFT: half a beat
					int q = kisteCur();
					name("FIND");
					if (q >= 0) {
						int v = ch("FIND", 0, -4, 4);
						LoopInfo& L = loop[q];
						if (v && L.whole)
							k.kOffset = k.kOffset + (float) v / (float) (L.l.bars * 4), k.kOffset -= std::floor(k.kOffset);
						else if (v) {
							float beat = (float) L.l.n / (float) (L.l.bars * (shift ? 8 : 4)), at = (float) L.t.start + (float) v * beat;
							if (at >= 0.f && at + (float) L.l.n < (float) L.l.total)
								L.t.start = (uint32_t) at, cut(L, kBars), touch();
							else
								at += (float) L.from, kisteSpot(at < 0.f ? 0u : (uint32_t) at);
						}
					}
					SN(vl, "BEAT +-");
					break;
				}
				case 3: {
					int q = kisteCur();
					name("POSITION");
					if (q >= 0) {
						const LoopInfo& L = loop[q];
						float at = (float) (kSpot != ~0u && nJobs ? kSpot : L.from);
						if (d && !L.whole)
							at = clampf(at + (float) d * (float) L.all * 0.01f, 0.f, (float) L.all), kisteSpot((uint32_t) at);
						SN(vl, "%d%%", (int) (100.f * at / (float) (L.all + 1)));
					}
					break;
				}
				case 4: {
					int v0 = kBars == 1 ? 0 : kBars == 2 ? 1 : 2, v = ch("BARS", v0, 0, 2);
					if (v != v0)
						setBars(1 << v);
					SN(vl, "%d", 1 << v);
					break;
				}
				case 5: pc("START", k.kOffset); break;
				case 6: {
					int v = ch("PITCH", (int) std::lround(k.kPitch), -12, 12);
					if (d)
						k.kPitch = (float) v;
					SN(vl, "%+d", v);
					break;
				}
				case 7: {
					int v0 = k.kSpeed < 0.7f ? 0 : k.kSpeed < 1.5f ? 1 : 2, v = ch("SPEED", v0, 0, 2);
					if (v != v0)
						k.kSpeed = v == 0 ? 0.5f : v == 1 ? 1.f : 2.f;
					SN(vl, "%s", v == 0 ? "1/2" : v == 1 ? "1X" : "2X");
					break;
				}
				case 8: pc("LEVEL", k.level[X_KISTE]); break;
				case 9: pc("FILTER", k.kFilter, -1.f, 1.f); break;
				case 10: pc("LOW", k.kLow); break;
				case 11: pc("MID", k.kMid); break;
				case 12: pc("HIGH", k.kHigh); break;
				case 13: pc("DRIVE", k.kDrive); break;
				default: pc("VINYL", k.kVinyl); break;
			}
			break;
		case P_BREAK:
			switch (kn) {
				case 2: {
					int v = ch("PITCH", (int) std::lround(k.bPitch), -12, 12);
					if (d)
						k.bPitch = (float) v;
					SN(vl, "%+d", v);
					break;
				}
				case 3: pc("DECAY", k.bDecay); break;
				case 4: pc("STUTTER", k.bStutter); break;
				case 5: pc("SHUFFLE", k.bShuffle); break;
				case 6: pc("AUTO-CUT", k.bCut); break;
				case 7:
					pc("MORPH", k.bMorph);
					if (d)
						touch();
					break;
				case 8: pc("PUNCH", k.bPunch); break;
				case 9: pc("FILTER", k.bFilter, -1.f, 1.f); break;
				case 10: {
					int v = ch("START", (int) std::lround(k.bA * 16.f), 0, 15);
					if (d)
						k.bA = (float) v / 16.f;
					break;
				}
				case 11: {
					int v = ch("END", (int) std::lround(k.bB * 8.f), 1, 8);
					if (d)
						k.bB = (float) v / 8.f;
					SN(vl, "%d/8", v);
					break;
				}
				case 12: pc("HALL", k.hall[X_BREAK]); break;
				case 13: pc("DRIVE", k.bDrive); break;
				default: pc("LEVEL", k.level[X_BREAK]); break;
			}
			break;
		case P_KIT: {
			KitPar& p = dsp->kit[voice];
			switch (kn) {
				case 2: {
					int v = ch("SAMPLE", 0, -1, 1);
					if (v)
						stepSample(voice, v);
					snprintf(vl, 12, "%s", kitv[voice].name);
					break;
				}
				case 3:
					pc("RANDOM", p.random);
					if (d > 0 && p.have < KIT_VAR)
						kitVariants(voice);
					break;
				case 4: pc("LEVEL", p.level); break;
				case 5: {
					int v = ch("TUNE", (int) std::lround(p.tune), -24, 24);
					if (d)
						p.tune = (float) v;
					SN(vl, "%+d", v);
					break;
				}
				case 6: pc("DECAY", p.decay); break;
				case 7: pc("START", p.start); break;
				case 8: pc("DRIVE", p.drive); break;
				case 9: pc("BITS", p.bits); break;
				case 10: pc("CUTOFF", p.cut); break;
				case 11: pc("PAN", p.pan, -1.f, 1.f); break;
				case 12: {
					p.repType = ch("REP TYPE", p.repType, 0, NUM_REP - 1);
					SN(vl, "%s", REPN[p.repType]);
					break;
				}
				case 13: {
					p.repGrid = ch("REP GRID", p.repGrid, 2, 8);
					SN(vl, "%dX", p.repGrid);
					break;
				}
				default: pc("CHANCE", p.chance); break;
			}
			break;
		}
		case P_SOUND: {
			float lo, hi;
			bool lg;
			const char* n;
			float* v = sndPar(sound, kn - 2, lo, hi, lg, n);
			if (!v) {
				none_();
				break;
			}
			name(n);
			if (d) {
				*v = lg ? clampf(*v * std::pow(hi / lo, (float) d * 0.01f), lo, hi) : clampf(*v + (float) d * 0.01f * (hi - lo), lo, hi);
				if (kn < 14)
					sendSound(sound);
			}
			SN(vl, "%d", (int) std::lround(100.f * (lg ? std::log(*v / lo) / std::log(hi / lo) : (*v - lo) / (hi - lo))));
			break;
		}
		case P_FX:
			switch (kn) {
				case 2: pc("DJ FILTER", k.djFilter, -1.f, 1.f); break;
				case 3: pc("COLOR", k.colorAmt); break;
				case 4: pc("WIDTH", k.width); break;
				case 5: pc("HALL", k.hallAmt); break;
				case 6: pc("SIZE", k.hallSize), k.hallFb = d ? clampf(k.hallFb + (float) d * 0.004f, 0.4f, 0.95f) : k.hallFb; break;
				case 7: pc("DAMP", k.hallDamp); break;
				case 8: pc("PRE", k.hallPre); break;
				case 9: pc("HALL DUCK", k.hallDuck); break;
				case 10: pc("ECHO", k.echoAmt); break;
				case 11: pc("FEEDBACK", k.echoFb); break;
				case 12: pc("TONE", k.echoTone); break;
				case 13: pc("TAPE", k.echoWow); break;
				default: pc("ECHO DUCK", k.echoDuck); break;
			}
			break;
		case P_SONG:
			switch (kn) {
				case 2: swing(); break;
				case 3: key_(); break;
				case 4: form = ch("FORM", form, 0, NUM_FORMS - 1, true), snprintf(vl, 12, "%s", FORMS[form].name); break;
				case 5: case 6: case 7: case 8: case 9: case 10: mix(kn - 5); break;
				case 11: {
					int v = ch("ROW", rowSel, 0, rows ? rows - 1 : 0);
					if (v != rowSel && !(songMode && dsp->playing))
						rowSel = v, cur = row[v].slot, touch();
					SN(vl, "%d", rowSel + 1);
					break;
				}
				case 12:
					name("BARS");
					if (rows)
						row[rowSel].bars = (uint8_t) ch("BARS", row[rowSel].bars, 1, 32);
					break;
				case 13:
					name("FILL");
					if (rows)
						row[rowSel].fill = (uint8_t) ch("FILL", row[rowSel].fill, 0, 1), SN(vl, "%s", row[rowSel].fill ? "ON" : "OFF");
					break;
				default: {
					int v = ch("MUTATE", 0, -1, 1);
					if (v) {
						pushUndo(123);
						static const int RW[6] = {R_KICK, R_SNARE, R_HAT, R_BASS, R_MEL, R_PADS};
						for (int g = 0; g < 6; g++)
							if (!(rowLock >> RW[g] & 1) && !(s.mute >> RW[g] & 1))
								mutate(g);
					}
					break;
				}
			}
			break;
		case P_SEEDS: {
			Seed& a = s.seed[gs[0]];
			auto sp = [&](const char* n, int i, int hi) {
				name(n);
				if (n[0] == '-')
					return;
				if (d) {
					pushUndo(124);
					int v = clampi(a.p[i] + d, 0, hi);
					for (int q = 0; q < ng; q++)
						s.seed[gs[q]].p[i] = (uint8_t) v, rollGroup(s, gs[q]);
				}
				SN(vl, "%d", a.p[i]);
			};
			switch (kn) {
				case 2: {
					int g = ch("GENERATOR", a.gen, 0, 7, true);
					if (g != a.gen) {
						pushUndo(122);
						for (int q = 0; q < ng; q++)
							s.seed[gs[q]].gen = (uint8_t) g, rollGroup(s, gs[q]);
					}
					SN(vl, "%s", GENS[g]);
					break;
				}
				case 3:
					if (a.gen == GN_GENRA) {
						int t = gs[0] < 3 ? T_DRUMS : gs[0] == 3 ? T_BASS : gs[0] == 4 ? T_MEL : T_PAD;
						pc("DENSITY", knobs.dens[t]);
						if (d)
							touch();
					} else
						sp("DENSITY", 0, 100);
					break;
				case 4: sp(a.gen == GN_GENRA ? "-" : "RANGE", 1, 100); break;
				case 5: case 6: case 7: case 8: sp(GENP[a.gen & 7][kn - 5], kn - 3, 100); break;
				case 9: sp("ROTATE", 7, 15); break;
				case 10: {
					int v = ch("MUTATE", 0, -1, 1);
					if (v) {
						pushUndo(123);
						for (int q = 0; q < ng; q++)
							mutate(gs[q]);
					}
					break;
				}
				case 14: mix(gs[0] < 3 ? (int) X_DRUMS : X_BASS + gs[0] - 3); break;
				default: none_(); break;
			}
			break;
		}
		case P_STEPS: {
			Hit* h = nullptr;
			Note* n = nullptr;
			PadEv* e = nullptr;
			if (d)
				pushUndo(125), bake(stepMode == 0 ? T_DRUMS : stepMode == 1 ? T_BASS : stepMode == 2 ? T_MEL : T_PAD);
			if (!stepMode)
				h = &s.p.drum[HH_OF[voice]][stepSel];
			else if (stepMode < 3)
				n = &(stepMode == 1 ? s.p.bass : s.p.mel)[stepSel];
			else
				e = &s.p.pad[stepSel];
			bool is = h ? h->vel > 0.f : n ? n->pitch >= 0 : e->pitch[0] >= 0;
			static float dummy = 0.f;
			float& vel = !is ? dummy : h ? h->vel : n ? n->vel : e->vel;
			float& off = !is ? dummy : h ? h->off : n ? n->off : e->off;
			float& cha = !is ? dummy : h ? h->chance : n ? n->chance : e->chance;
			dummy = 0.f;
			switch (kn) {
				case 2: {
					int v = ch("STEP", stepSel, 0, LEN - 1);
					if (v != stepSel)
						stepSel = v, vb = v / 16;
					SN(vl, "%d", v + 1);
					break;
				}
				case 3: pc("VELOCITY", vel, 0.02f, 1.f); break;
				case 4: pc("CHANCE", cha); break;
				case 5: pc("TIMING", off, -0.45f, 0.45f); break;
				case 6:
					if (h) {
						int v = ch("ROLL", h->ratchet, 1, 8);
						if (is)
							h->ratchet = (uint8_t) v;
					} else {
						int v = ch("LENGTH", (int) ((n ? n->len : e->len) + 0.5f), 1, 32);
						if (is && d)
							(n ? n->len : e->len) = (float) v;
					}
					break;
				case 7: {
					uint8_t& q = h ? h->cond : n ? n->cond : e->cond;
					int v = ch("EVERY", q ? 2 : 1, 1, 2);
					if (is)
						q = v == 2;
					SN(vl, v == 2 ? "2ND" : "TIME");
					break;
				}
				case 8:
					if (n) {
						int v = ch("SLIDE", n->slide, 0, 1);
						if (is)
							n->slide = v;
						SN(vl, "%s", v ? "ON" : "OFF");
					} else
						none_();
					break;
				case 14: mix(stepMode ? X_BASS + stepMode - 1 : (int) X_DRUMS); break;
				default: none_(); break;
			}
			if (d)
				touch();
			break;
		}
		default: none_(); break;
	}
}
void App::knob(int kn, int d) {
	if (!d || kn < 0 || kn > 14)
		return;
	if (shift)
		shiftUsed = true, map = false;
	int m = d < 0 ? -d : d, a = m == 1 ? 1 : m == 2 ? 3 : m == 3 ? 6 : m * 3; // faster turning goes further
	(void) a;
	char n[16], v[16];
	par(kn, d < 0 ? -a : a, n, v);
	lastKnob = kn, knobAt = now;
	if (n[0] != '-')
		say("%s  %s", n, v);
}
} // namespace gp
