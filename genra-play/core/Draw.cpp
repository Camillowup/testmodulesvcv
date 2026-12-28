// SPDX-License-Identifier: GPL-3.0-only
// GENRA PLAY: the screen (320 x 240), and the plain C side of the app.
#include "App.hpp"
#include <cstdio>

namespace gp {
using namespace hh;
static int clampi(int v, int a, int b) { return v < a ? a : v > b ? b : v; }
static const uint32_t MUT = 0xa4a8b3, BAR = 0x22242a, LINE = 0x2c2f37, BOX = 0x12131a, WH = 0xffffff, OR = 0xff8a2a, RE = 0xff5a4f, VI = 0x8b7bff, TE = 0x5de0c5, FX = 0x4f9dff, MG = 0xd95cf0, YE = 0xffd23c, GN = 0x45d068;
static const uint32_t MIXC[6] = {0x8b7bff, 0xff5a4f, 0xb6f23a, 0x5de0c5, 0xe8709f, 0xff8a2a};
static const char* const MIXN[6] = {"DRUMS", "BREAK", "BASS", "MELODY", "PADS", "KISTE"};
static const uint32_t PARTC[6] = {0x3ec9e8, 0x49c952, 0xf5d535, 0x9a6be8, 0xeb5aa0, 0xe8483b};
static const char* const KITN[8] = {"KICK", "SNARE", "RIM", "CLAP", "CH", "OH", "TOM", "PERC"};
static const char* const GENS[8] = {"GENRA", "EUCLID", "MARKOV", "LIFE", "ARP", "CALL", "CANON", "SHIFT"};

/** The top line: the page, or for a moment what was just done. */
void App::head(const char* title, uint32_t rgb, const char* right, uint32_t rrgb) {
	if (toastOn) {
		pl_rect(0, 0, 320, 28, WH);
		pl_text(160, 4, FT_L, 0, 1, toast);
		return;
	}
	char b[24];
	pl_rect(0, 0, 320, 28, BAR);
	pl_text(8, 4, FT_L, rgb, 0, title);
	snprintf(b, sizeof b, "%d", (int) (dsp->c.bpm + 0.5f));
	pl_text(312, 7, FT_M, dsp->playing ? GN : MUT, 2, b);
	if (right)
		pl_text(284, 7, FT_M, rrgb, 2, right);
}
/** Some knobs of the page with their values. */
void App::foot(const int* k, int n) {
	pl_rect(0, 196, 320, 1, LINE);
	char a[16], v[16];
	for (int i = 0; i < n; i++) {
		int x = 320 * (2 * i + 1) / (2 * n);
		a[0] = v[0] = 0;
		par(k[i], 0, a, v);
		v[9] = 0;
		bool hot = lastKnob == k[i] && now - knobAt < 1500;
		pl_text(x, 200, FT_S, hot ? WH : MUT, 1, a);
		pl_text(x, 215, FT_M, WH, 1, v);
	}
}
void App::wave(int x, int y, int w, int h, const int16_t* d, uint32_t from, uint32_t n, int ch, uint32_t rgb, int bars) {
	if (!d || n < 16)
		return;
	for (int i = 0; i < bars; i++) {
		uint32_t a = from + (uint32_t) ((float) n * (float) i / (float) bars), len = n / (uint32_t) bars;
		int top = 0;
		uint32_t st = len / 24 + 1;
		for (uint32_t q = 0; q < len; q += st) {
			int v = d[(size_t) (a + q) * (size_t) ch];
			v = v < 0 ? -v : v;
			top = v > top ? v : top;
		}
		int e = top * h / 32768;
		e = e < 1 ? 1 : e;
		int x0 = x + w * i / bars, x1 = x + w * (i + 1) / bars;
		pl_rect(x0, y + (h - e) / 2, x1 - x0 > 2 ? x1 - x0 - 1 : 1, e, rgb);
	}
}
/** SHIFT held: what every pad does. */
void App::drawMap() {
	static const char* const PG[8] = {"MAIN", "KISTE", "BREAK", "KIT", "SOUND", "FX", "SONG", "SEEDS"};
	Cell x;
	for (int r = 0; r < 8; r++) {
		int y = r * 30;
		for (int c = 0; c < 16; c++) {
			cell(r, c, x);
			if (!x.w)
				continue;
			uint32_t col = x.rgb;
			int hi = (int) ((col >> 16 & 255) * 3 + (col >> 8 & 255) * 6 + (col & 255)) / 10;
			pl_rect(c * 18, y, x.w * 18 - 1, 29, hi < 12 ? 0x16181d : col);
			uint32_t tc = hi > 110 ? 0x000000 : hi < 12 ? MUT : WH;
			char a[12];
			snprintf(a, sizeof a, "%s", x.t);
			char* sp = strchr(a, ' ');
			int cx = c * 18 + x.w * 9;
			if (sp && x.w < 4) {
				*sp = 0;
				pl_text(cx, y + 3, FT_XS, tc, 1, a), pl_text(cx, y + 14, FT_XS, tc, 1, sp + 1);
			} else {
				if (x.w == 2)
					a[9] = 0;
				pl_text(cx, y + 9, FT_XS, tc, 1, a);
			}
		}
		pl_rect(289, y, 31, 29, page == r ? WH : 0x22242a);
		pl_text(304, y + 9, FT_XS, page == r ? 0 : MUT, 1, PG[r]);
	}
}
/** The encoder held: what every knob does. */
void App::drawKnobs() {
	static const char* const K[NUM_PAGES][4] = {{"NEW", "LOCK CHORDS", "BAR -", "BAR +"}, {"NEXT", "NEXT LOOP", "BACK", "KEEP"}, {"NEXT", "NEW DICE", "BACK", "PRINT"}, {"RANDOM", "AS IT WAS", "KIT -", "KIT +"}, {"NEW", "AS IT WAS", "SOUND -", "SOUND +"}, {"HOLD", "ALL OFF", "PRESET -", "PRESET +"}, {"MAKE SONG", "PLAY SONG", "ROW -", "ROW +"}, {"NEW", "KEEP", "SEED -", "SEED +"}, {"DRUMS", "NOTES", "BAR -", "BAR +"}, {"LOAD", "SAVE", "-", "+"}};
	char t[64];
	snprintf(t, sizeof t, "LEFT KEYS: %s, %s", K[page][0], K[page][1]);
	pl_text(4, 0, FT_S, MUT, 0, t);
	snprintf(t, sizeof t, "BELOW: %s, PLAY, %s", K[page][2], K[page][3]);
	pl_text(4, 12, FT_S, MUT, 0, t);
	char a[16], v[16];
	for (int k = 0; k < 15; k++) {
		int x = (k % 5) * 64, y = 26 + (k / 5) * 71;
		a[0] = v[0] = 0;
		par(k, 0, a, v);
		v[9] = 0;
		pl_rect(x + 1, y, 62, 68, BOX);
		pl_text(x + 32, y + 12, FT_S, k < 2 ? WH : OR, 1, a);
		pl_text(x + 32, y + 34, FT_M, WH, 1, v);
	}
}

// ------------------------------------------------------------------------------------------------ the pages
void App::dMain() {
	const Slot& s = S();
	char b[32], k[12];
	snprintf(b, sizeof b, "%s%s", STYLES[styleSel].shortName, styleSel != set.style ? "?" : "");
	keyName(set.key, k, 12);
	head(b, styleSel != set.style ? OR : WH, k);
	int st = stepNow();
	for (int i = 0; i < BARS; i++) {
		chordName(s.p.bar[i], b, 12);
		bool on = st >= 0 ? st / 16 == i : vb == i;
		pl_rect(8 + i * 77, 33, 73, 19, on ? LINE : 0x0e0f12);
		pl_text(44 + i * 77, 35, FT_M, on ? WH : MUT, 1, b);
		if (vb == i)
			pl_rect(8 + i * 77, 51, 73, 2, OR);
	}
	Cell x;
	static const int RW[6] = {-1, R_BREAK, R_BASS, R_MEL, R_PADS, R_KISTE};
	static const int GP[6] = {0, -1, S_BASS, S_MEL, S_PADS, -1};
	for (int i = 0; i < 6; i++) {
		int y = 57 + i * 22;
		pl_text(8, y + 1, FT_M, MIXC[i], 0, MIXN[i]);
		for (int c = 0; c < 16; c++) {
			uint32_t col = 0;
			for (int r = i ? RW[i] : 0; r < (i ? RW[i] + 1 : 3); r++) {
				cell(r, c, x);
				if (x.rgb > col && x.rgb != 0x101116)
					col = x.rgb;
			}
			pl_rect(70 + c * 11 + (c >> 2), y, 9, 16, col ? col : 0x1b1d22);
		}
		const char* t = i == 1 ? (br[s.brk >= 0 ? s.brk : brk].ok ? br[s.brk >= 0 ? s.brk : brk].name : "-") : i == 5 ? (kisteNow(s) ? lib.f[loop[kisteCur()].file].name : "-") : s.p.edited[i ? i - 1 : 0] ? "BY HAND" : GENS[s.seed[GP[i]].gen & 7];
		snprintf(b, 9, "%s", t);
		pl_text(314, y + 3, FT_S, MUT, 2, b);
	}
	static const int F[6] = {5, 6, 7, 8, 9, 10};
	foot(F, 6);
	float lv[6] = {knobs.dens[T_DRUMS], dsp->c.level[X_BREAK], knobs.dens[T_BASS], knobs.dens[T_MEL], knobs.dens[T_PAD], dsp->c.level[X_KISTE]};
	for (int i = 0; i < 6; i++)
		pl_rect(6 + i * 53, 234, 42, 3, LINE), pl_rect(6 + i * 53, 234, (int) (42.f * lv[i]), 3, MIXC[i]);
}
void App::dKiste() {
	char b[40], k[12];
	keyName(set.key, k, 12);
	head("KISTE", OR, k);
	int q = kisteCur();
	if (browse >= 0 && browse < lib.n[KD_KISTE]) {
		pl_text(8, 32, FT_M, MUT, 0, "PUSH TO LOAD");
		for (int i = -2; i <= 4; i++) {
			int n = browse + i;
			if (n < 0 || n >= lib.n[KD_KISTE])
				continue;
			const File& f = lib.f[lib.of[KD_KISTE][n]];
			if (!i)
				pl_rect(4, 90, 312, 19, dim(OR, 0.4f));
			pl_text(10, 91 + i * 19, FT_M, i ? MUT : WH, 0, f.name);
			pl_text(310, 93 + i * 19, FT_S, MUT, 2, lib.d[f.dir].name);
		}
	} else if (q < 0) {
		pl_text(160, 70, FT_L, WH, 1, !lib.done() ? "READING THE CARD" : lib.n[KD_KISTE] ? "NEXT BRINGS A LOOP" : "NO LOOPS YET");
		pl_text(160, 100, FT_M, MUT, 1, "PUT WAV FILES INTO THE FOLDERS");
		pl_text(160, 118, FT_M, MUT, 1, "MUSIC AND LOOPS ON THE SD CARD");
	} else {
		const LoopInfo& L = loop[q];
		const File& f = lib.f[L.file];
		pl_text(8, 32, FT_M, WH, 0, f.name);
		if (S().kiste >= 0)
			snprintf(b, sizeof b, "PAD %d", S().kiste + 1), pl_text(312, 32, FT_M, OR, 2, b);
		char kn[12] = "-";
		if (L.key >= 0) {
			hh::Key z;
			z.root = L.key % 12, z.minor = L.key < 12;
			keyName(z, kn, 12);
		}
		snprintf(b, sizeof b, "%s   %d BPM   %s   %s", lib.d[f.dir].name, (int) (L.t.bpm + 0.5f), kn, L.whole ? "LOOP" : "SONG");
		pl_text(8, 50, FT_S, MUT, 0, b);
		// where in the song
		pl_rect(8, 70, 304, 12, BOX);
		if (L.whole)
			pl_rect(8, 70, 304, 12, dim(OR, 0.3f));
		else {
			float a = (float) (L.from + L.l.start) / (float) L.all, w = (float) L.l.n / (float) L.all;
			pl_rect(8 + (int) (304.f * a), 68, clampi((int) (304.f * w), 4, 304), 16, OR);
		}
		wave(8, 90, 304, 84, L.l.d, L.l.start, L.l.n, L.l.ch, OR, 76);
		for (int i = 1; i < L.l.bars * 4; i++)
			pl_rect(8 + 304 * i / (L.l.bars * 4), 90, 1, 84, i & 3 ? 0x30333b : MUT);
		if (dsp->playing)
			pl_rect(8 + (int) (dsp->kPos * 304.f), 86, 2, 92, WH);
		int fr = 0;
		for (int p : kPad)
			fr += p >= 0;
		snprintf(b, sizeof b, "%s   %d OF 8 PADS", nJobs && job[0].type == 1 ? "LOADING" : kNext >= 0 ? "NEXT IS READY" : "", fr);
		pl_text(312, 180, FT_S, MUT, 2, b);
	}
	static const int F[5] = {3, 4, 7, 6, 8};
	foot(F, 5);
}
void App::dBreak() {
	const Ctl& c = dsp->c;
	int x = S().brk >= 0 ? S().brk : brk;
	const BrkInfo& B = br[x];
	char b[40];
	static const char* const RA[8] = {"MIRROR", "BOUNCE", "HALVES", "THREES", "SNARES", "KICKS", "SKIP", "SCATTER"};
	snprintf(b, sizeof b, "BREAK %c", 'A' + x);
	head(b, RE, c.bRearr >= 0 ? RA[c.bRearr] : nullptr, GN);
	if (browse >= 0 && browse < lib.n[KD_BREAK]) {
		pl_text(8, 32, FT_M, MUT, 0, "PUSH TO LOAD");
		for (int i = -2; i <= 4; i++) {
			int n = browse + i;
			if (n < 0 || n >= lib.n[KD_BREAK])
				continue;
			if (!i)
				pl_rect(4, 90, 312, 19, dim(RE, 0.4f));
			pl_text(10, 91 + i * 19, FT_M, i ? MUT : WH, 0, lib.f[lib.of[KD_BREAK][n]].name);
			pl_text(310, 93 + i * 19, FT_S, MUT, 2, lib.d[lib.f[lib.of[KD_BREAK][n]].dir].name);
		}
	} else if (!B.ok)
		pl_text(160, 90, FT_L, WH, 1, nJobs ? "LOADING" : "EMPTY");
	else {
		pl_text(8, 32, FT_M, WH, 0, B.name);
		snprintf(b, sizeof b, "%d BARS   %d BPM   %s", B.l.bars, (int) (B.bpm + 0.5f), c.replace ? "WITHOUT KIT" : "WITH KIT");
		pl_text(8, 50, FT_S, MUT, 0, b);
		if (printBuf)
			pl_text(312, 32, FT_M, YE, 2, "PRINT");
		int n = B.l.bars * 16, on = dsp->playing ? dsp->brkStep * 16 / n : -1;
		static const uint32_t KC[5] = {0x30343c, 0xe8453c, 0x5aa9ff, 0xe8453c, 0xe9b93f};
		for (int i = 0; i < 16; i++) {
			int px = 8 + i * 19, st = i * n / 16;
			if (i == on)
				pl_rect(px, 72, 18, 116, 0x12301b);
			for (int q = 0; q < n / 16; q++)
				pl_rect(px + 1 + q * 16 / (n / 16), 74, 16 / (n / 16) - (n > 16), 5, KC[B.kinds[(st + q) & 63] & 7 ? (B.kinds[(st + q) & 63] > 4 ? 4 : B.kinds[(st + q) & 63]) : 0]);
			wave(px + 1, 84, 16, 84, B.l.d, B.l.start + (uint32_t) ((float) B.l.n * (float) i / 16.f), B.l.n / 16, B.l.ch, i == on ? WH : RE, 8);
			snprintf(b, 8, "%d", i + 1);
			pl_text(px + 9, 173, FT_S, i == on ? WH : MUT, 1, b);
		}
	}
	static const int F[5] = {2, 4, 6, 7, 14};
	foot(F, 5);
}
void App::dKit() {
	char b[40], kn[24];
	snprintf(b, sizeof b, "KIT %s", kitName(kn));
	head(b, VI);
	for (int i = 0; i < 8; i++) {
		const KitPar& p = dsp->kit[i];
		int x = 4 + i * 39;
		pl_rect(x, 33, 37, 42, voice == i ? 0x2a2550 : BOX);
		if (p.have && p.s[0].n > 100)
			wave(x + 2, 35, 33, 38, p.s[0].d, 0, p.s[0].n < 26000 ? p.s[0].n : 26000, 1, p.mute ? 0x5b5e68 : VI, 16);
		pl_text(x + 18, 77, FT_S, voice == i ? WH : p.mute ? 0x5b5e68 : VI, 1, KITN[i]);
	}
	pl_rect(0, 93, 320, 1, LINE);
	const KitPar& p = dsp->kit[voice];
	pl_text(8, 98, FT_M, VI, 0, KITN[voice]);
	pl_text(64, 98, FT_M, WH, 0, kitv[voice].name);
	if (kitv[voice].file >= 0)
		snprintf(b, sizeof b, "%s   %d ON THE CARD", lib.d[lib.f[kitv[voice].file].dir].name, lib.n[voice]);
	else
		snprintf(b, sizeof b, "MADE BY SPLITTER");
	pl_text(8, 116, FT_S, MUT, 0, b);
	if (p.have)
		wave(8, 133, 304, 58, p.s[0].d, 0, p.s[0].n, 1, VI, 76);
	static const int F[6] = {4, 5, 6, 3, 10, 14};
	foot(F, 6);
}
void App::dSound() {
	static const char* const N[3] = {"BASS", "MELODY", "PADS"};
	static const char* const SN_[3][8] = {{"SUB", "808", "ANALOG", "REESE", "ACID", "UPRIGHT", "E-BASS", "GROWL"}, {"RHODES", "ORGAN", "BELL", "MARIMBA", "PLUCK", "SQUARE", "SAW LEAD", "FLUTE"}, {"BASS", "CELLO", "VIOLA", "VIOLIN", "BRASS", "ORGAN", "CHOIR", "SYNTH"}};
	uint32_t col = MIXC[X_BASS + sound];
	char b[40], k[12];
	keyName(set.key, k, 12);
	snprintf(b, sizeof b, "SOUND %s", N[sound]);
	head(b, col, k);
	for (int i = 0; i < 3; i++) {
		uint32_t c = MIXC[X_BASS + i];
		pl_rect(5 + i * 104, 33, 102, 38, i == sound ? dim(c, 0.3f) : BOX);
		pl_text(56 + i * 104, 35, FT_S, c, 1, N[i]);
		pl_text(56 + i * 104, 50, FT_M, i == sound ? WH : MUT, 1, SN_[i][model[i]]);
	}
	// the envelope
	float at, de, su, re, lo, hi;
	bool lg;
	const char* n;
	at = *sndPar(sound, 8, lo, hi, lg, n), de = *sndPar(sound, 9, lo, hi, lg, n), su = *sndPar(sound, 10, lo, hi, lg, n), re = *sndPar(sound, 11, lo, hi, lg, n);
	auto w = [](float s) { return (int) (24.f * std::log2(1.f + 14.f * s)); };
	int x0 = 10, x1 = x0 + 2 + w(at), x2 = x1 + 4 + w(de), x3 = x2 + 60, x4 = x3 + 4 + w(re), y0 = 186, y1 = 84, y2 = y0 - (int) (su * 102.f);
	if (x4 > 312)
		x4 = 312, x3 = x3 > 306 ? 306 : x3, x2 = x2 > 300 ? 300 : x2;
	pl_line(x0, y0, x1, y1, 32, col), pl_line(x1, y1, x2, y2, 32, col), pl_line(x2, y2, x3, y2, 32, col), pl_line(x3, y2, x4, y0, 32, col);
	snprintf(b, sizeof b, preSel[sound] >= 0 ? "PRESET %d" : "", preSel[sound] + 1);
	pl_text(312, 76, FT_M, WH, 2, b);
	const Ctl& c = dsp->c;
	int m = X_BASS + sound;
	snprintf(b, sizeof b, "%s%s%s OCT %+d", c.duck[m] > 0.f ? "DUCK  " : "", c.chorus >> m & 1 ? "CHORUS  " : "", c.lofi >> m & 1 ? "LO-FI  " : "", oct[sound]);
	pl_text(312, 94, FT_S, MUT, 2, b);
	static const int F[6] = {2, 5, 6, 7, 11, 14};
	foot(F, 6);
}
void App::dFx() {
	static const char* const DJ[8] = {"ECHO OUT", "STUTTER 1/4", "STUTTER 1/8", "STUTTER 1/16", "TAPE STOP", "BACKSPIN", "LOW CUT", "HIGH CUT"};
	static const char* const CO[8] = {"OFF", "VINYL", "TAPE", "LO-FI", "DRIVE", "CHORUS", "PHASER", "ISOLATOR"}, *const HA[7] = {"OFF", "ROOM", "PLATE", "HALL", "SPRING", "DARK", "BIG"}, *const EC[6] = {"OFF", "1/16", "1/8", "1/8 DOT", "1/4", "1/4 DOT"};
	const Ctl& c = dsp->c;
	char b[40];
	snprintf(b, sizeof b, "FX %d", fxSel + 1);
	head(b, FX, holdKey ? "HOLD" : nullptr, GN);
	const char *A[3] = {"COLOR", "HALL", "ECHO"}, *V[3] = {CO[c.color & 7], c.freeze ? "FREEZE" : HA[hallType % 7], EC[echoType % 6]};
	for (int i = 0; i < 3; i++) {
		pl_rect(5 + i * 104, 33, 102, 38, dim(FX, 0.3f));
		pl_text(56 + i * 104, 35, FT_S, FX, 1, A[i]);
		pl_text(56 + i * 104, 50, FT_M, WH, 1, V[i]);
	}
	int on = -1;
	for (int i = 0; i < 8; i++)
		if (c.dj >> i & 1)
			on = i;
	pl_rect(5, 77, 310, 42, on >= 0 ? 0x1a5a2c : BOX);
	pl_text(160, 79, FT_L, on >= 0 ? WH : 0x5b5e68, 1, on >= 0 ? DJ[on] : "DJ PADS");
	snprintf(b, sizeof b, "ON %s%s", c.apply < 0 ? "ALL" : MIXN[c.apply], c.kickDry ? "   KICK STAYS DRY" : "");
	pl_text(160, 102, FT_S, on >= 0 ? GN : 0x5b5e68, 1, b);
	pl_text(8, 142, FT_S, MUT, 0, "HALL"), pl_text(8, 162, FT_S, MUT, 0, "ECHO");
	for (int i = 0; i < 6; i++) {
		int x = 44 + i * 46;
		pl_text(x + 20, 125, FT_S, MIXC[i], 1, MIXN[i]);
		pl_rect(x, 144, 41, 9, LINE), pl_rect(x, 144, (int) (41.f * c.hall[i]), 9, MIXC[i]);
		pl_rect(x, 164, 41, 9, LINE), pl_rect(x, 164, (int) (41.f * c.echo[i]), 9, dim(MIXC[i], 0.6f));
	}
	static const int F[6] = {2, 3, 5, 6, 10, 11};
	foot(F, 6);
}
void App::dSong() {
	char b[40], k[12];
	keyName(set.key, k, 12);
	snprintf(b, sizeof b, "SONG %s", FORMS[form].name);
	head(b, MG, k);
	int at = clampi(rowSel - 3, 0, rows > 8 ? rows - 8 : 0), all = 0;
	for (int i = 0; i < rows; i++)
		all += row[i].bars;
	if (!rows) {
		pl_text(160, 80, FT_L, WH, 1, "MAKE BUILDS A SONG");
		pl_text(160, 108, FT_M, MUT, 1, "OUT OF THIS PATTERN");
	}
	const Bar* now_ = dsp->cur;
	for (int i = 0; i < 8 && at + i < rows; i++) {
		const SongRow& w = row[at + i];
		int y = 33 + i * 20, p = slot[w.slot].part;
		uint32_t c = p < 6 ? PARTC[p] : 0xb0b4c0;
		bool on = at + i == rowSel;
		pl_rect(5, y, 310, 19, on ? dim(c, 0.35f) : 0x14151b);
		snprintf(b, 8, "%d", at + i + 1);
		pl_text(22, y + 3, FT_S, MUT, 1, b);
		pl_rect(34, y + 3, 5, 13, c);
		pl_text(46, y + 2, FT_M, on ? WH : 0xd5d8e0, 0, slotName(w.slot, b));
		snprintf(b, 8, "%c%d", 'A' + w.slot / 16, w.slot % 16 + 1);
		pl_text(210, y + 2, FT_M, MUT, 1, b);
		if (on && songMode && dsp->playing && now_)
			snprintf(b, 16, "%d / %d", now_->bar + 1, w.bars);
		else
			snprintf(b, 8, "%d", w.bars);
		pl_text(260, y + 2, FT_M, WH, 1, b);
		if (w.fill)
			pl_text(300, y + 3, FT_S, YE, 1, "FILL");
	}
	if (rows) {
		int sec = (int) ((float) all * 240.f / dsp->c.bpm);
		snprintf(b, sizeof b, "%d BARS   %d:%02d", all, sec / 60, sec % 60);
		pl_text(8, 200, FT_M, MUT, 0, b);
	}
	pl_text(312, 200, FT_M, songMode ? GN : MUT, 2, songMode ? "SONG PLAYS" : "PATTERN LOOPS");
	snprintf(b, sizeof b, "NOW ON THE PADS: %s", slotName(cur, k));
	pl_text(8, 220, FT_S, MUT, 0, b);
}
void App::dSeeds() {
	static const char* const N[8] = {"KICK", "SNARE", "HAT", "BASS", "MELODY", "PADS", "DRUMS", "ALL"};
	static const char* const D[8] = {"writes like the style", "hits spread evenly", "steps and leaps", "Conway's cells", "runs through the chord", "a call and its answer", "follows itself", "a shift register"};
	int gs[6];
	groups(gs);
	Slot& s = S();
	const Seed& a = s.seed[gs[0]];
	char b[40], k[12];
	keyName(set.key, k, 12);
	snprintf(b, sizeof b, "SEEDS %s", N[group]);
	uint32_t col = gs[0] < 3 ? VI : MIXC[X_BASS + gs[0] - 3];
	if (group == 7)
		col = TE;
	head(b, col, k);
	pl_text(8, 34, FT_L, WH, 0, GENS[a.gen & 7]);
	pl_text(8, 58, FT_S, MUT, 0, D[a.gen & 7]);
	snprintf(b, 8, "%04d", a.seed);
	pl_text(312, 29, FT_XL, col, 2, b);
	pl_rect(5, 82, 310, 110, BOX);
	for (int i = 1; i < 4; i++)
		pl_rect(8 + i * 76, 82, 1, 110, LINE);
	int st = stepNow();
	int t = gs[0] < 3 ? 0 : gs[0] == 3 ? 1 : gs[0] == 4 ? 2 : 3, lo = 127, hi = 0;
	for (int i = 0; i < LEN && t; i++)
		for (int q = 0; q < (t == 3 ? 4 : 1); q++) {
			int p = t == 1 ? base.bass[i].pitch : t == 2 ? base.mel[i].pitch : base.pad[i].pitch[q];
			if (p >= 0)
				lo = p < lo ? p : lo, hi = p > hi ? p : hi;
		}
	if (hi - lo < 8)
		hi = lo + 8;
	for (int i = 0; i < LEN; i++) {
		int x = 8 + i * 19 / 4;
		if (i == st)
			pl_rect(x, 82, 1, 110, WH);
		if (!t) {
			for (int v = 0; v < 8; v++)
				if (base.drum[HH_OF[v]][i].vel > 0.f) {
					int g = v == 0 ? 0 : v < 4 ? 1 : 2;
					bool mine = group >= 6 || group == g;
					pl_rect(x, 86 + (7 - v) * 13, 4, 9, !mine ? 0x33363e : s.lock[g] >> i & 1 ? YE : VI);
				}
		} else
			for (int q = 0; q < (t == 3 ? 4 : 1); q++) {
				int p = t == 1 ? base.bass[i].pitch : t == 2 ? base.mel[i].pitch : base.pad[i].pitch[q];
				if (p >= 0)
					pl_rect(x, 184 - (p - lo) * 96 / (hi - lo), 4, 6, s.lock[gs[0]] >> i & 1 ? YE : col);
			}
	}
	static const int F[5] = {3, 4, 5, 6, 9};
	foot(F, 5);
}
void App::dSteps() {
	char b[40];
	static const char* const N[4] = {"DRUMS", "BASS", "MELODY", "PADS"};
	uint32_t col = stepMode ? MIXC[X_BASS + stepMode - 1] : VI;
	snprintf(b, sizeof b, "STEPS %s", N[stepMode]);
	char r[12];
	snprintf(r, sizeof r, "BAR %d", vb + 1);
	head(b, col, r);
	Cell x;
	for (int q = 0; q < 8; q++) {
		int y = 32 + q * 20;
		if (!stepMode)
			pl_text(4, y + 2, FT_S, voice == q ? WH : MUT, 0, KITN[q]);
		else {
			int n = rollNote(q);
			snprintf(b, 8, "%s%d", NOTE_NAMES[n % 12], n / 12 - 1);
			pl_text(4, y + 2, FT_S, (n - set.key.root) % 12 == 0 ? WH : MUT, 0, b);
		}
		for (int c = 0; c < 16; c++) {
			cell(q, c, x);
			int px = 42 + c * 17 + (c >> 2) * 2;
			if (vb * 16 + c == stepSel && (stepMode || voice == q))
				pl_rect(px - 1, y - 1, 17, 19, MUT);
			pl_rect(px, y, 15, 17, x.rgb && x.rgb != 0x101116 && x.rgb != 0x141518 ? x.rgb : 0x1b1d22);
		}
	}
	static const int F[6] = {2, 3, 4, 5, 6, 7};
	foot(F, 6);
}
void App::dSave() {
	char b[64];
	head("SAVE", GN);
	for (int i = 0; i < 16; i++) {
		int x = 5 + (i % 4) * 78, y = 34 + (i / 4) * 36;
		pl_rect(x, y, 75, 33, slotSel == i ? WH : slotUsed[i] ? 0x1a5a2c : BOX);
		snprintf(b, 8, "%d", i + 1);
		pl_text(x + 37, y + 2, FT_M, slotSel == i ? 0 : WH, 1, b);
		pl_text(x + 37, y + 18, FT_S, slotSel == i ? 0 : MUT, 1, slotUsed[i] ? "SONG" : "-");
	}
	snprintf(b, sizeof b, kNoCard ? "NO CARD" : !lib.done() ? "READING THE CARD" : "%d SAMPLES   %d LOOPS   %d BREAKS   %d KITS", lib.nf, lib.n[KD_KISTE], lib.n[KD_BREAK], 15 + lib.nKits);
	pl_text(160, 184, FT_S, MUT, 1, b);
	pl_rect(0, 200, 320, 1, LINE);
	pl_text(8, 206, FT_M, 0x4f82ff, 0, "LOAD: UPPER LEFT KEY");
	pl_text(8, 222, FT_M, GN, 0, "SAVE: LOWER LEFT KEY");
	snprintf(b, sizeof b, "0.3   D%d.%d%d   CPU %d%%", note[0], note[1], note[2], cpu);
	pl_text(312, 222, FT_S, 0x5b5e68, 2, b);
}
void App::draw() {
	dirty = false;
	if (pushIs && !pushTurned && !kmap && now - pushAt > 300)
		kmap = true;
	if (map)
		drawMap();
	else if (kmap)
		drawKnobs();
	else
		switch (page) {
			case P_MAIN: dMain(); break;
			case P_KISTE: dKiste(); break;
			case P_BREAK: dBreak(); break;
			case P_KIT: dKit(); break;
			case P_SOUND: dSound(); break;
			case P_FX: dFx(); break;
			case P_SONG: dSong(); break;
			case P_SEEDS: dSeeds(); break;
			case P_STEPS: dSteps(); break;
			default: dSave(); break;
		}
}
} // namespace gp

// ------------------------------------------------------------------------------------------------ plain C
using namespace gp;
static App* A;
static Dsp* D;
struct AppMem {
	App app;
	Big big;
};
extern "C" {
size_t genra_fast_size(void) { return sizeof(Dsp); }
size_t genra_app_size(void) { return sizeof(AppMem); }
uint32_t genra_pool_size(void) { return (uint32_t) (App::KS * App::KCAP + 9 * App::BCAP + NUM_KIT * (KIT_VAR + 1) * App::KITCAP); }
void genra_init(const pl_mem* m, uint32_t seed) {
	D = new (m->fast) Dsp();
	AppMem* q = (AppMem*) m->app; // zeroed; what is not nought is set in init()
	A = &q->app;
	A->init(D, &q->big, m->pool, m->poolSamples, seed);
}
void genra_audio(float* L, float* R, size_t n) {
	if (!D)
		return;
	for (; n >= (size_t) BLOCK; n -= BLOCK, L += BLOCK, R += BLOCK)
		D->render(L, R);
}
void genra_poll(void) { A->poll(); }
void genra_pad(int r, int c, int d) { A->pad(r, c, d); }
void genra_knob(int k, int d) { A->knob(k, d); }
void genra_encoder(int d) { A->encoder(d); }
void genra_push(int d) { A->pushed(d); }
void genra_key(int k, int d) { A->key(k, d); }
void genra_button(int b, int d) { A->button(b, d); }
void genra_leds(uint8_t o[8][20][3]) { A->leds(o); }
void genra_draw(void) { A->draw(); }
int genra_dirty(void) {
	static int was = -2;
	int s = D->playing ? D->step : -1;
	if (A->pushIs && !A->kmap && A->now - A->pushAt > 300)
		A->dirty = true;
	if (s != was)
		was = s, A->dirty = true;
	return A->dirty;
}
void genra_load(int pc) { A->load(pc); }
void genra_note(int s, int f, int l) { A->note[0] = s, A->note[1] = f, A->note[2] = l; }
}
