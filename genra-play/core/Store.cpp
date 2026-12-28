// SPDX-License-Identifier: GPL-3.0-only
// GENRA PLAY: what comes from the card, in the background: KISTE's loops, breaks, the kit's sounds; saving and loading.
#include "App.hpp"
#include <cstdio>

namespace gp {
using namespace hh;
enum JobT { J_LOOP = 1, J_BREAK, J_KIT, J_MADE, J_SPLIT };
struct SplSet {
	const char* name;
	uint32_t seed;
	bool free;
	float kick;
};
static const SplSet SETS[15] = {
    {"DUSTY BOOM BAP", 170, false, 1.f}, {"PAPER SNARE", 226, false, 1.f}, {"BASEMENT KIT", 240, false, 1.2f}, {"CRATE DIGGER", 254, false, 1.f}, {"TAPE HISS", 702, false, 1.f},
    {"COLD COFFEE", 828, false, 1.f}, {"808 SLIDE", 29619, false, 2.4f}, {"ICE CHAIN", 32468, false, 2.f}, {"WAREHOUSE", 149, false, 1.f}, {"STEEL FLOOR", 156, false, 1.f},
    {"CLICK HOUSE", 198, false, 0.8f}, {"RUST", 380, false, 1.f}, {"ELECTRO BREAK", 114, false, 1.f}, {"SPACE FUNK", 1752, false, 1.f}, {"BROKEN ROBOT", 4711, true, 1.f}};
static int clampi(int v, int a, int b) { return v < a ? a : v > b ? b : v; }

void App::addJob(int type, int a, int b, int file, uint32_t from) {
	for (int i = (jobState ? 1 : 0); i < nJobs; i++) // the same place again: the newer one counts
		if (job[i].type == type && ((type == J_LOOP && job[i].b == b && b < 2) || (type != J_LOOP && job[i].a == a && (type == J_BREAK || type == J_MADE || job[i].b == b)))) {
			if (type == J_LOOP)
				a = job[i].a;
			job[i] = {(uint8_t) type, (uint8_t) a, (uint8_t) b, file, from};
			return;
		}
	if (nJobs < 48)
		job[nJobs++] = {(uint8_t) type, (uint8_t) a, (uint8_t) b, file, from};
}

// ------------------------------------------------------------------------------------------------ KISTE
int App::pickFile(int kind) {
	int top = kind == KD_KISTE && kFolder < 15 && kFolder < lib.nFolders ? lib.folder[kFolder] : -1, n = 0, got = -1;
	for (int i = 0; i < lib.n[kind]; i++) {
		int f = lib.of[kind][i];
		if (top >= 0 && !lib.below(lib.f[f].dir, top))
			continue;
		if (rng.below(++n) == 0)
			got = f;
	}
	return got;
}
int App::freeLoop() {
	const Bar *a = dsp->cur, *b = dsp->next;
	auto busy = [&](int s) {
		for (int p : kPad)
			if (p == s)
				return true;
		if (s == kCur || s == kNext || s == kPrev[0] || s == kPrev[1])
			return true;
		for (int i = 0; i < nJobs; i++)
			if (job[i].type == J_LOOP && job[i].a == s)
				return true;
		return (a && a->kiste.d == kMem[s]) || (b && b->kiste.d == kMem[s]);
	};
	for (int round = 0; round < 3; round++) {
		for (int s = 0; s < KS; s++)
			if (!busy(s))
				return s;
		if (round < 2)
			kPrev[1 - round] = -1;
	}
	return -1;
}
void App::preload() {
	if (kNext >= 0 || !lib.done() || !lib.n[KD_KISTE])
		return;
	for (int i = 0; i < nJobs; i++)
		if (job[i].type == J_LOOP && job[i].b == 0)
			return;
	int f = kFile >= 0 ? kFile : pickFile(KD_KISTE);
	if (f < 0)
		f = lib.of[KD_KISTE][rng.below(lib.n[KD_KISTE])];
	int s = freeLoop();
	if (s >= 0)
		addJob(J_LOOP, s, 0, f, ~0u);
}
void App::kisteUse(int s) {
	if (s != kCur) {
		kPrev[1] = kPrev[0], kPrev[0] = kCur;
		if (kPrev[1] == s)
			kPrev[1] = -1;
	}
	kCur = s;
	S().kiste = -1;
	dsp->c.mute &= (uint8_t) ~(1u << R_KISTE);
	cut(loop[s], kBars);
	autoSpeed();
	touch();
}
void App::kisteNext() {
	if (!lib.done()) {
		kWant = true;
		say("READING THE CARD");
		return;
	}
	if (!lib.n[KD_KISTE]) {
		say("NO WAV IN MUSIC OR LOOPS");
		return;
	}
	if (kNext < 0) {
		kWant = true;
		preload();
		say("LOADING");
		return;
	}
	int s = kNext;
	kNext = -1, kWant = false;
	kisteUse(s);
	say("%s", lib.f[loop[s].file].name);
	preload();
}
void App::kisteBack() {
	int s = kPrev[0];
	if (s < 0) {
		say("NO MORE BACK");
		return;
	}
	kPrev[0] = kPrev[1], kPrev[1] = kCur, kCur = s;
	if (kPrev[1] == kPrev[0])
		kPrev[1] = -1;
	S().kiste = -1;
	autoSpeed();
	touch();
	say("BACK");
}
/** The same song at another place. */
void App::kisteSpot(uint32_t from) {
	int k = kisteCur();
	if (k < 0 || loop[k].file < 0)
		return;
	const LoopInfo& L = loop[k];
	if (L.whole) {
		say("A LOOP, NOT A SONG");
		return;
	}
	uint32_t top = L.all > 400000 ? L.all - 400000 : 0;
	kSpot = from > top ? top : from;
	for (int i = 0; i < nJobs; i++)
		if (job[i].type == J_LOOP && job[i].b == 1 && !(i == 0 && jobState)) {
			job[i].from = kSpot;
			return;
		}
	int s = freeLoop();
	if (s >= 0)
		addJob(J_LOOP, s, 1, L.file, kSpot);
}
void App::keep(int p) {
	int k = kisteCur();
	if (k < 0)
		return;
	for (int i = 0; i < 8; i++)
		if (kPad[i] == k) {
			say("IT IS ON PAD %d", i + 1);
			return;
		}
	for (int i = 0; i < 8 && p < 0; i++)
		if (kPad[i] < 0)
			p = i;
	if (p < 0) {
		say("ALL 8 PADS ARE TAKEN");
		return;
	}
	kPad[p] = k;
	say("LOOP ON PAD %d", p + 1);
}
void App::kistePad(int p) {
	if (kPad[p] < 0) {
		keep(p);
		return;
	}
	S().kiste = (int8_t) (S().kiste == p ? -1 : p);
	autoSpeed();
	touch();
	if (!dsp->playing)
		prepare(), stale = false, dsp->push(CM_KISTE);
}
/** The bars that loop, out of what is in memory. */
void App::cut(LoopInfo& i, int bars) {
	if (i.file < 0)
		return;
	Loop& l = i.l;
	float bar = i.t.bpm > 0.f ? 240.f / i.t.bpm * l.rate : (float) i.t.len / (float) i.t.bars;
	uint32_t room = l.total > i.t.start ? l.total - i.t.start : 0;
	int b = bars;
	while (b > 1 && (float) b * bar > (float) room + 400.f)
		b /= 2;
	l.start = i.t.start, l.bars = b;
	l.n = (uint32_t) ((float) b * bar);
	if (i.whole && b == i.t.bars)
		l.n = i.t.len;
	if (l.start + l.n > l.total)
		l.n = l.total - l.start;
}
void App::setBars(int b) {
	kBars = b;
	int k = kisteCur();
	if (k < 0)
		return;
	LoopInfo& L = loop[k];
	cut(L, b);
	if (L.l.bars < b && L.l.ch == 2 && !L.whole) { // more than fits in stereo: again, mono
		int s = freeLoop();
		if (s >= 0)
			addJob(J_LOOP, s, 1, L.file, L.from + L.t.start);
	}
	autoSpeed();
	touch();
}
/** Half or double speed when the tempi are far apart; FOLLOW KEY. */
void App::autoSpeed() {
	int k = kisteCur();
	if (k < 0)
		return;
	const LoopInfo& L = loop[k];
	if (L.t.bpm > 0.f) {
		float r = dsp->c.bpm / L.t.bpm;
		dsp->c.kSpeed = r > 1.45f ? 0.5f : r < 0.69f ? 2.f : 1.f;
	}
	if (kFollow && L.key >= 0) {
		int a = L.key % 12, b = set.key.root;
		if (L.key >= 12)
			a += 9; // the relative minor
		if (!set.key.minor)
			b += 9;
		int d = (((b - a) % 12) + 12) % 12;
		dsp->c.kPitch = (float) (d > 6 ? d - 12 : d), dsp->c.kSlice = true;
	}
}
void App::loopDone(int s) {
	LoopInfo& L = loop[s];
	const char* nm = lib.f[L.file].name;
	L.t = Tempo();
	if (L.whole)
		L.t = tempoOfLoop(L.l.total, L.l.rate, nm);
	else {
		L.t = tempoOfSong(L.l.d, L.l.total, L.l.ch, L.l.rate, kBars, work);
		if (L.t.bpm <= 0.f)
			L.t.bpm = dsp->c.bpm, L.t.start = 0, L.t.bars = kBars, L.t.len = (uint32_t) ((float) kBars * 240.f / L.t.bpm * L.l.rate);
	}
	L.bpm = L.t.bpm;
	L.key = (int8_t) keyOf(L.l.d, L.l.total, L.l.ch, L.l.rate);
	cut(L, L.whole ? clampi(kBars, 1, L.t.bars) : kBars);
}

// ------------------------------------------------------------------------------------------------ BREAK
void App::setBreak(int b) {
	brk = b;
	S().brk = (int8_t) b;
	dsp->c.mute &= (uint8_t) ~(1u << R_BREAK);
	touch();
	say("BREAK %c %s", 'A' + b, br[b].ok ? br[b].name : "EMPTY");
}
void App::loadBreak(int b, int file) {
	if (file >= 0)
		addJob(J_BREAK, b, 0, file);
}
void App::nextBreak(int d) {
	dsp->c.mute &= (uint8_t) ~(1u << R_BREAK);
	if (!lib.done() || !lib.n[KD_BREAK]) { // no breaks on the card: another of our own
		uint32_t w = br[brk].file < 0 ? br[brk].made + (uint32_t) d : rng.next() & 1023;
		addJob(J_MADE, brk, 0, (int) (w & 1023));
		say("BREAK %c: OWN %d", 'A' + brk, (int) (w & 1023) + 1);
		return;
	}
	int at = -1, n = lib.n[KD_BREAK];
	for (int i = 0; i < n; i++)
		if (lib.of[KD_BREAK][i] == br[brk].file)
			at = i;
	at = at < 0 ? rng.below(n) : ((at + d) % n + n) % n;
	loadBreak(brk, lib.of[KD_BREAK][at]);
	say("%s", lib.f[lib.of[KD_BREAK][at]].name);
}
/** A break of our own: GENRA's drums with the kit, mixed down. */
void App::breakBuiltin(int b, int which) {
	static const char* const W[8] = {"Boom", "Break", "Jungle", "Soul", "Drum & Bass", "Jazz", "Electro", "Dusty"};
	Rng r;
	r.seed((uint32_t) which * 7919u + 13u);
	Settings q = set;
	for (int i = 0; i < NUM_STYLES; i++)
		if (strstr(STYLES[(i + which * 5) % NUM_STYLES].name, W[which & 7])) {
			q.style = (i + which * 5) % NUM_STYLES;
			break;
		}
	q.drumMode = 0;
	const Style& st = STYLES[q.style];
	tmp.clear();
	generate(tmp, T_DRUMS, q, none, pads, r.next(), false, st.bpm);
	Knobs k;
	k.dens[T_DRUMS] = 0.7f;
	Render& R = mixed;
	hh::render(tmp, k, R);
	int16_t* d = bMem[bFree];
	float bpm = clampf(dsp->c.bpm, 78.f, 175.f), step = 15.f / bpm * SR;
	int n = (int) (32.f * step), end = n + 400;
	if (end > BCAP)
		end = BCAP;
	memset(d, 0, (size_t) end * 2);
	for (int s = 0; s < 32; s++)
		for (int v = 0; v < DRUMS; v++) {
			const Hit& h = R.drum[v][s];
			const Smp& x = dsp->kit[KIT_OF[v]].s[0];
			if (h.vel <= 0.f || !x.d)
				continue;
			float swing = (s & 1) ? (st.swing - 0.5f) * step : 0.f;
			int at = (int) ((float) s * step + swing + clampf(h.off, 0.f, 0.4f) * step);
			float g = 0.7f * h.vel * (v == KICK ? 0.75f : v == CH || v == OH ? 0.35f : 0.65f), inc = x.rate / SR, p = 0.f;
			int to = at + 26000; // until its next hit, or half a second
			for (int q = s + 1; q < 32; q++)
				if (R.drum[v][q].vel > 0.f) {
					int z = (int) ((float) q * step);
					to = z < to ? z : to;
					break;
				}
			if (to > end)
				to = end;
			for (int i = at; i < to && p < (float) x.n - 2.f; i++, p += inc) {
				int j = (int) p;
				float y = (float) d[i] + g * (float) x.d[j];
				d[i] = (int16_t) clampf(y, -32000.f, 32000.f);
			}
		}
	BrkInfo& B = br[b];
	B.l = Loop();
	B.l.d = d, B.l.n = (uint32_t) n, B.l.total = (uint32_t) end, B.l.bars = 2;
	B.file = -1, B.bpm = bpm, B.made = (uint32_t) which;
	snprintf(B.name, sizeof B.name, "OWN %d", which + 1);
	breakDone(b);
}
/** What was written to the free memory is break b now; its old memory is the free one. */
void App::breakDone(int b) {
	BrkInfo& B = br[b];
	int was = -1;
	for (int i = 0; i < 9; i++) {
		bool used = i == bFree;
		for (int k = 0; k < 8; k++)
			used |= k != b && br[k].ok && br[k].l.d == bMem[i];
		if (!used && was < 0)
			was = i;
	}
	bFree = was < 0 ? bFree : was;
	kindsOf(B.l, B.kinds);
	B.ok = true;
	touch();
}
void App::startPrint() {
	if (printBuf) {
		say("PRINT IS RUNNING");
		return;
	}
	if (!dsp->playing || !br[brk].ok) {
		say("PRINT NEEDS PLAY");
		return;
	}
	printTo = -1;
	for (int i = 0; i < 8 && printTo < 0; i++)
		if (!br[i].ok)
			printTo = i;
	if (printTo < 0)
		printTo = 7;
	int bars = br[brk].l.bars < 2 ? 2 : br[brk].l.bars;
	while (bars > 1 && (float) bars * 16.f * dsp->period() > (float) (BCAP - 600))
		bars /= 2;
	printBuf = bMem[bFree];
	printLen = (uint32_t) ((float) bars * 16.f * dsp->period()) + 256;
	dsp->recN = 0, dsp->recLen = printLen, dsp->recArm = true;
	dsp->rec = printBuf;
	say("PRINT TO %c", 'A' + printTo);
}
void App::finishPrint() {
	dsp->rec = nullptr;
	BrkInfo& B = br[printTo];
	B.l = Loop();
	B.l.d = printBuf, B.l.total = printLen, B.l.n = printLen - 256;
	B.l.bars = clampi((int) ((float) B.l.n / (16.f * dsp->period()) + 0.5f), 1, 8);
	B.file = -1, B.made = 5000, B.bpm = dsp->c.bpm;
	snprintf(B.name, sizeof B.name, "PRINT");
	printBuf = nullptr;
	breakDone(printTo);
	say("PRINTED: BREAK %c", 'A' + printTo);
	printTo = -1;
}

// ------------------------------------------------------------------------------------------------ the kit
const char* App::kitName(char* b) const {
	if (kitNo < 15)
		return SETS[kitNo].name;
	if (lib.done() && kitNo - 15 < lib.nKits)
		return lib.d[lib.kit[kitNo - 15]].name;
	snprintf(b, 24, "KIT %d", kitNo + 1);
	return b;
}
/** The voice's memory that nothing plays from. */
int16_t* App::kitFree(int v) const {
	for (int i = 0; i <= KIT_VAR; i++) {
		bool used = false;
		for (int k = 0; k < KIT_VAR; k++)
			used |= dsp->kit[v].s[k].d == kitMem[v][i];
		if (!used)
			return kitMem[v][i];
	}
	return kitMem[v][KIT_VAR];
}
void App::kitSet(int v, int var, const Smp& s) {
	KitPar& p = dsp->kit[v];
	p.s[var].n = 0;
	p.s[var].d = s.d, p.s[var].rate = s.rate, p.s[var].n = s.n;
	if (p.have <= var)
		p.have = var + 1;
	dirty = true;
}
/** A file for the voice out of the kit's folder. */
int App::kitFile(int v, int skip) const {
	if (kitNo < 15 || kitNo - 15 >= lib.nKits)
		return -1;
	int top = lib.kit[kitNo - 15], n = 0;
	for (int pass = 0; pass < 2; pass++) {
		int c = 0;
		for (int i = 0; i < lib.n[v]; i++)
			if (lib.below(lib.f[lib.of[v][i]].dir, top)) {
				if (pass && c == skip % n)
					return lib.of[v][i];
				c++;
			}
		if (!(n = c))
			return -1;
	}
	return -1;
}
void App::loadKit(int no) {
	int all = 15 + (lib.done() ? lib.nKits : 0);
	kitNo = ((no % all) + all) % all;
	kitDice = 0;
	for (int v = 0; v < NUM_KIT; v++)
		basic(v);
}
void App::basic(int v) {
	int f = kitFile(v, (int) kitDice);
	if (f >= 0)
		addJob(J_KIT, v, 0, f);
	else
		addJob(J_SPLIT, v, 0, kitNo < 15 ? kitNo : 0);
	dsp->kit[v].have = dsp->kit[v].have ? 1 : 0;
}
void App::rndKit() {
	for (int v = 0; v < NUM_KIT; v++)
		if (!(rowLock >> rowOfKit(v) & 1))
			newSample(v);
	say("RANDOM KIT");
}
void App::newSample(int v) {
	if (lib.done() && lib.n[v] > 0)
		addJob(J_KIT, v, 0, lib.of[v][rng.below(lib.n[v])]);
	else
		addJob(J_SPLIT, v, 0, 100 + rng.below(9900));
	dsp->kit[v].have = dsp->kit[v].have ? 1 : 0;
}
void App::stepSample(int v, int d) {
	if (lib.done() && lib.n[v] > 0) {
		int at = -1, n = lib.n[v];
		for (int i = 0; i < n; i++)
			if (lib.of[v][i] == kitv[v].file)
				at = i;
		at = at < 0 ? 0 : ((at + d) % n + n) % n;
		for (int i = jobState ? 1 : 0; i < nJobs; i++) // turned on while one waits
			if (job[i].type == J_KIT && job[i].a == v && !job[i].b)
				for (int k = 0; k < n; k++)
					if (lib.of[v][k] == job[i].file)
						at = ((k + d) % n + n) % n;
		addJob(J_KIT, v, 0, lib.of[v][at]);
		say("%s", lib.f[lib.of[v][at]].name);
	} else {
		int s = kitv[v].file < 0 ? (int) kitv[v].seed : 0;
		addJob(J_SPLIT, v, 0, clampi(s + d, 0, 9999));
	}
}
void App::kitVariants(int v) {
	KitPar& p = dsp->kit[v];
	for (int k = p.have; k < KIT_VAR; k++)
		if (lib.done() && lib.n[v] > 0) {
			int f = kitFile(v, (int) (rng.next() & 1023));
			addJob(J_KIT, v, k, f >= 0 ? f : lib.of[v][rng.below(lib.n[v])]);
		} else
			addJob(J_SPLIT, v, k, 100 + rng.below(9900));
}

// ------------------------------------------------------------------------------------------------ one piece at a time
void App::doJobs() {
	if (!cardSeen) {
		if (pl_card()) {
			cardSeen = true;
			lib.begin();
		} else
			lib.scan = -1;
		dirty = true;
		if (!cardSeen) {
			cardSeen = kNoCard = true;
			for (int b = 2; b < 8; b++)
				addJob(J_MADE, b, 0, b);
		}
	}
	if (!lib.done() && !nJobs) {
		if (!lib.step()) { // all read
			for (int i = 0; i < 16; i++)
				slotUsed[i] = lib.saves >> i & 1;
			int m = lib.n[KD_BREAK];
			for (int b = 2; b < 8 && m; b++)
				if (b - 2 < m)
					addJob(J_BREAK, b, 0, lib.of[KD_BREAK][m <= 6 ? b - 2 : rng.below(m)]);
			for (int b = 2 + (m < 6 ? m : 6); b < 8; b++)
				addJob(J_MADE, b, 0, b);
			if (kWant)
				kisteNext();
			say(lib.nf ? "%d SAMPLES ON THE CARD" : "NO WAV ON THE CARD", lib.nf);
		}
		return;
	}
	if (!nJobs) {
		preload();
		return;
	}
	Job j = job[0];
	bool done = false, bad = false;
	switch (j.type) {
		case J_LOOP: {
			LoopInfo& L = loop[j.a];
			if (!jobState) {
				L.file = -1;
				const File& f = lib.f[j.file];
				if (!wavHead(f.cluster, f.size, wav)) {
					bad = true;
					break;
				}
				float rate = (float) wav.rate;
				L = LoopInfo();
				L.file = -1, L.all = wav.frames, L.key = -1;
				L.whole = (float) wav.frames < 13.f * rate;
				bool mono = wav.ch == 1 || (L.whole ? wav.frames * 2 > (uint32_t) KCAP : kBars >= 4);
				L.l.ch = mono ? 1 : 2, L.l.rate = rate, L.l.d = kMem[j.a];
				uint32_t cap = (uint32_t) KCAP / L.l.ch;
				if (cap > (uint32_t) (17.f * rate))
					cap = (uint32_t) (17.f * rate);
				uint32_t from = 0;
				if (!L.whole) {
					uint32_t top = wav.frames > cap ? wav.frames - cap : 0;
					from = j.from != ~0u ? j.from : (uint32_t) (rng.uni() * (float) top);
					if (from > top)
						from = top;
				}
				L.from = from;
				jobLen = wav.frames - from < cap ? wav.frames - from : cap;
				jobPos = 0, jobState = 1;
				if (pl_seek(wav.data + from * (uint32_t) (wav.ch * wav.bits / 8)))
					bad = true;
				break;
			}
			if (jobState == 1) {
				int want = (int) (jobLen - jobPos < 2048 ? jobLen - jobPos : 2048);
				int got = want > 0 ? wavRead(wav, kMem[j.a] + (size_t) jobPos * L.l.ch, want, L.l.ch) : 0;
				jobPos += (uint32_t) got;
				if (got < want || jobPos >= jobLen)
					jobState = 2;
				break;
			}
			if (jobPos < 4000) {
				bad = true;
				break;
			}
			L.l.total = jobPos, L.file = j.file;
			loopDone(j.a);
			done = true;
			break;
		}
		case J_BREAK: {
			if (printBuf)
				return;
			if (!jobState) {
				const File& f = lib.f[j.file];
				if (!wavHead(f.cluster, f.size, wav)) {
					bad = true;
					break;
				}
				jobLen = wav.frames < (uint32_t) BCAP ? wav.frames : (uint32_t) BCAP, jobPos = 0, jobState = 1;
				break;
			}
			int want = (int) (jobLen - jobPos < 2048 ? jobLen - jobPos : 2048);
			int got = want > 0 ? wavRead(wav, bMem[bFree] + jobPos, want, 1) : 0;
			jobPos += (uint32_t) got;
			if (got == want && jobPos < jobLen)
				break;
			if (jobPos < 4000) {
				bad = true;
				break;
			}
			BrkInfo& B = br[j.a];
			B.l = Loop();
			B.l.d = bMem[bFree], B.l.total = jobPos, B.l.rate = (float) wav.rate;
			Tempo t = tempoOfLoop(jobPos, B.l.rate, lib.f[j.file].name);
			if (jobPos > (uint32_t) (6.f * B.l.rate) && wav.frames > (uint32_t) BCAP) { // a long one: find the bars
				t = tempoOfSong(B.l.d, jobPos, 1, B.l.rate, 2, work);
				if (t.bpm <= 0.f)
					t = tempoOfLoop(jobPos, B.l.rate, "");
			}
			B.l.n = t.len, B.l.start = t.start, B.l.bars = clampi(t.bars, 1, 4);
			if (t.bars > 4) // the first four
				B.l.n = t.len / (uint32_t) (t.bars / 4);
			B.file = j.file, B.bpm = t.bpm;
			memcpy(B.name, lib.f[j.file].name, sizeof B.name);
			breakDone(j.a);
			done = true;
			break;
		}
		case J_KIT: {
			static int16_t* to;
			if (!jobState) {
				const File& f = lib.f[j.file];
				if (!wavHead(f.cluster, f.size, wav)) {
					bad = true;
					break;
				}
				to = kitFree(j.a);
				jobLen = wav.frames < (uint32_t) KITCAP ? wav.frames : (uint32_t) KITCAP, jobPos = 0, jobState = 1;
			}
			int want = (int) (jobLen - jobPos < 4096 ? jobLen - jobPos : 4096);
			int got = want > 0 ? wavRead(wav, to + jobPos, want, 1) : 0;
			jobPos += (uint32_t) got;
			if (got == want && jobPos < jobLen)
				break;
			if (jobPos < 64) {
				bad = true;
				break;
			}
			for (uint32_t i = 0; i < 200 && i < jobPos; i++) // no click at the end
				to[jobPos - 1 - i] = (int16_t) (to[jobPos - 1 - i] * (int) i / 200);
			Smp s;
			s.d = to, s.n = jobPos, s.rate = (float) wav.rate;
			kitSet(j.a, j.b, s);
			if (!j.b) {
				kitv[j.a].file = j.file;
				memcpy(kitv[j.a].name, lib.f[j.file].name, 24);
				if (dsp->kit[j.a].random > 0.f)
					kitVariants(j.a);
			}
			done = true;
			break;
		}
		case J_MADE:
			if (printBuf)
				return;
			breakBuiltin(j.a, j.file);
			done = true;
			break;
		case J_SPLIT: { // SPLITTER draws a sound
			static int16_t* to;
			const SplSet& X = SETS[j.file < 15 ? j.file : 0];
			if (!jobState) {
				spr = splitter::build(splitter::voiceSeed(j.file < 15 ? X.seed : (uint32_t) j.file, j.a == K_CLAP ? CLAP : j.a == K_RIM ? RIM : HH_OF[j.a]), 0.f, HH_OF[j.a], j.file < 15 && X.free);
				splitter::Mods m;
				m.decay = j.a == K_KICK && j.file < 15 ? X.kick : 1.f;
				spv = splitter::Voice();
				spv.start(spr, m, 1.f, SR);
				to = kitFree(j.a);
				jobPos = 0, jobState = 1, spPeak = 0.f;
				break;
			}
			uint32_t e = jobPos + 1500 < (uint32_t) KITCAP ? jobPos + 1500 : (uint32_t) KITCAP;
			for (; jobPos < e && spv.active; jobPos++)
{
				float y = spv.next();
				spPeak = std::fabs(y) > spPeak ? std::fabs(y) : spPeak;
				spRaw[jobPos] = y;
			}
			if (spv.active && jobPos < (uint32_t) KITCAP)
				break;
			for (uint32_t i = 0; i < jobPos; i++)
				to[i] = (int16_t) (spRaw[i] * 23000.f / (spPeak > 1e-6f ? spPeak : 1.f));
			for (uint32_t i = 0; i < 400 && i < jobPos; i++)
				to[jobPos - 1 - i] = (int16_t) (to[jobPos - 1 - i] * (int) i / 400);
			Smp s;
			s.d = to, s.n = jobPos;
			kitSet(j.a, j.b, s);
			if (!j.b) {
				kitv[j.a].file = -1, kitv[j.a].seed = (uint32_t) j.file;
				if (j.file < 15)
					memcpy(kitv[j.a].name, X.name, strlen(X.name) + 1);
				else
					snprintf(kitv[j.a].name, 24, "SPLITTER %d", j.file);
				if (dsp->kit[j.a].random > 0.f)
					kitVariants(j.a);
			}
			done = true;
			break;
		}
		default: done = true;
	}
	if (!done && !bad)
		return;
	jobState = 0;
	nJobs--;
	for (int i = 0; i < nJobs; i++)
		job[i] = job[i + 1];
	dirty = true;
	if (j.type == J_LOOP) {
		if (bad) {
			loop[j.a].file = -1;
			lib.f[j.file].kind = KD_NONE; // not asked again
			for (int i = 0; i < lib.n[KD_KISTE]; i++)
				if (lib.of[KD_KISTE][i] == j.file) {
					lib.of[KD_KISTE][i] = lib.of[KD_KISTE][--lib.n[KD_KISTE]];
					break;
				}
			if (kFile == j.file)
				kFile = -1;
			return;
		}
		if (j.b == 0) {
			kNext = j.a;
			if (kWant)
				kisteNext();
		} else if (j.b == 1) {
			int k = kisteCur();
			for (int p = 0; p < 8; p++) // a pad's loop moved: it stays on its pad
				if (kPad[p] == k && S().kiste == p) {
					kPad[p] = j.a;
					cut(loop[j.a], kBars);
					autoSpeed(), touch();
					return;
				}
			if (kCur >= 0 && loop[kCur].file == j.file) // the place before is no step BACK
				kCur = j.a, cut(loop[j.a], kBars), autoSpeed(), touch();
			else
				kisteUse(j.a);
		} else if (j.b == 10) {
			kCur = j.a;
			touch();
		} else {
			kPad[j.b - 2] = j.a;
			touch();
		}
	} else if (bad && j.type != J_MADE)
		say("CANNOT READ %s", lib.f[j.file].name);
}

// ------------------------------------------------------------------------------------------------ saving
namespace {
struct IO {
	uint8_t* b;
	uint32_t n, cap;
	bool w, ok;
	/** `n` bytes, as the difference to `d` (or to nought), runs of nought packed. */
	void raw(void* p, uint32_t m, const void* d = nullptr) {
		uint8_t* x = (uint8_t*) p;
		const uint8_t* y = (const uint8_t*) d;
		uint32_t i = 0;
		while (i < m && ok) {
			if (w) {
				uint32_t z = i;
				while (z < m && z - i < 65535 && x[z] == (y ? y[z] : 0))
					z++;
				uint32_t k = z;
				while (k < m && k - z < 255 && !(k + 3 < m && x[k] == (y ? y[k] : 0) && x[k + 1] == (y ? y[k + 1] : 0) && x[k + 2] == (y ? y[k + 2] : 0) && x[k + 3] == (y ? y[k + 3] : 0)))
					k++;
				if (n + 3 + (k - z) > cap) {
					ok = false;
					return;
				}
				b[n++] = (uint8_t) (z - i), b[n++] = (uint8_t) ((z - i) >> 8), b[n++] = (uint8_t) (k - z);
				for (uint32_t q = z; q < k; q++)
					b[n++] = (uint8_t) (x[q] ^ (y ? y[q] : 0));
				i = k;
			} else {
				if (n + 3 > cap) {
					ok = false;
					return;
				}
				uint32_t z = b[n] | b[n + 1] << 8, k = b[n + 2];
				n += 3;
				if (i + z + k > m || n + k > cap || z + k == 0) {
					ok = false;
					return;
				}
				for (uint32_t q = 0; q < z; q++, i++)
					x[i] = y ? y[i] : 0;
				for (uint32_t q = 0; q < k; q++, i++)
					x[i] = (uint8_t) (b[n++] ^ (y ? y[i] : 0));
			}
		}
	}
	template <class T> void v(T& x) { raw(&x, sizeof x); }
};
struct Kp { // the kit's knobs
	float level, tune, decay, start, drive, bits, cut, pan, random, chance;
	int repType, repGrid;
	uint8_t mute, solo;
	uint32_t seed;
	char path[100];
};
struct Lp {
	uint32_t from;
	uint8_t bars, has;
	char path[100];
};
struct Bp {
	int32_t made;
	uint8_t has;
	char path[100];
};
struct Head_ {
	char magic[4];
	uint32_t slot, ctl, set;
};
} // namespace

static uint32_t songIO(App& a, IO& io) {
	Head_ h = {{'G', 'P', 'L', '1'}, (uint32_t) sizeof(Slot), (uint32_t) sizeof(Ctl), (uint32_t) sizeof(Settings)}, q = h;
	io.v(q);
	if (!io.ok || memcmp(&q, &h, sizeof h)) {
		io.ok = false;
		return 0;
	}
	io.v(a.dsp->c), io.v(a.set), io.v(a.knobs);
	uint8_t used[App::SLOTS];
	for (int i = 0; i < App::SLOTS; i++)
		used[i] = a.slot[i].used;
	io.v(used);
	a.tmp.clear();
	for (int i = 0; i < App::SLOTS; i++)
		if (used[i]) {
			io.raw(&a.slot[i].p, sizeof(Pattern), &a.tmp);
			io.raw((uint8_t*) &a.slot[i] + offsetof(Slot, used), sizeof(Slot) - offsetof(Slot, used));
		} else if (!io.w)
			a.slot[i].used = 0;
	io.v(a.row), io.v(a.rows), io.v(a.form), io.v(a.cur), io.v(a.rowLock), io.v(a.lockChords);
	io.v(a.brk), io.v(a.kBars), io.v(a.kFollow), io.v(a.kitNo);
	io.v(a.model), io.v(a.oct), io.v(a.preSel);
	auto beb = [&](gfm::BebenSound& s) {
		if (!io.w)
			s = gfm::BEBENS[0]; // (its name: never read from the card)
		const char* nm = s.name;
		io.v(s), s.name = nm;
	};
	auto fnk = [&](gfm::FunkeSound& s) {
		const char* nm = gfm::FUNKES[0].name;
		io.v(s), s.name = nm;
	};
	beb(a.bas);
	for (auto& f : a.fun)
		fnk(f);
	for (auto& t : a.pre)
		for (SoundPre& p : t) {
			io.v(p.ok), io.v(p.model);
			beb(p.b), fnk(p.f);
		}
	io.v(a.fxp), io.v(a.fxSel), io.v(a.hallType), io.v(a.echoType), io.v(a.latch);
	io.v(a.kept), io.v(a.keptGroup), io.v(a.keptOk);
	return io.n;
}
bool App::save(int i) {
	IO io = {(uint8_t*) blob, 0, sizeof blob, true, true};
	songIO(*this, io);
	for (int v = 0; v < NUM_KIT; v++) {
		const KitPar& p = dsp->kit[v];
		Kp k;
		memset(&k, 0, sizeof k);
		k.level = p.level, k.tune = p.tune, k.decay = p.decay, k.start = p.start, k.drive = p.drive, k.bits = p.bits, k.cut = p.cut, k.pan = p.pan, k.random = p.random, k.chance = p.chance;
		k.repType = p.repType, k.repGrid = p.repGrid, k.mute = p.mute, k.solo = p.solo, k.seed = kitv[v].seed;
		if (kitv[v].file >= 0)
			lib.path(kitv[v].file, k.path, sizeof k.path);
		io.v(k);
	}
	for (int p = 0; p < 9; p++) {
		Lp k;
		memset(&k, 0, sizeof k);
		int s = p < 8 ? kPad[p] : kCur;
		if (s >= 0 && loop[s].file >= 0) {
			k.has = 1, k.from = loop[s].from, k.bars = (uint8_t) loop[s].l.bars;
			lib.path(loop[s].file, k.path, sizeof k.path);
		}
		io.v(k);
	}
	for (int b = 0; b < 8; b++) {
		Bp k;
		memset(&k, 0, sizeof k);
		k.has = br[b].ok, k.made = (int32_t) br[b].made;
		if (br[b].file >= 0)
			lib.path(br[b].file, k.path, sizeof k.path);
		io.v(k);
	}
	char n[13];
	snprintf(n, sizeof n, "GENRA%02d.GPL", i + 1);
	if (!io.ok || pl_save(n, blob, io.n)) {
		say(io.ok ? "NOT SAVED: CARD?" : "NOT SAVED: TOO BIG");
		return false;
	}
	slotUsed[i] = 1, slotSel = i;
	say("SAVED %d", i + 1);
	return true;
}
bool App::loadSong(int i) {
	if (!lib.done()) {
		say("READING THE CARD");
		return false;
	}
	char n[13];
	uint32_t len = 0;
	snprintf(n, sizeof n, "GENRA%02d.GPL", i + 1);
	if (pl_load(n, blob, sizeof blob, &len) || len < 20) {
		say("NOTHING IN %d", i + 1);
		return false;
	}
	// check it all before anything is touched: the parts' headers
	{
		IO t = {(uint8_t*) blob, 0, len, false, true};
		Head_ h = {{'G', 'P', 'L', '1'}, (uint32_t) sizeof(Slot), (uint32_t) sizeof(Ctl), (uint32_t) sizeof(Settings)}, q;
		t.v(q);
		if (!t.ok || memcmp(&q, &h, sizeof h)) {
			say("FROM ANOTHER VERSION");
			return false;
		}
	}
	play(false);
	dsp->next = nullptr;
	nJobs = 0, jobState = 0, unN = 0;
	defaults();
	IO io = {(uint8_t*) blob, 0, len, false, true};
	songIO(*this, io);
	dsp->c.dj = 0, dsp->c.bGest = 0, dsp->c.bRepeat = -1, dsp->c.freeze = false;
	cur = clampi(cur, 0, SLOTS - 1), rows = clampi(rows, 0, ROWS), form = clampi(form, 0, NUM_FORMS - 1), brk = clampi(brk, 0, 7), fxSel = clampi(fxSel, 0, 7);
	set.style = clampi(set.style, 0, NUM_STYLES - 1);
	kitNo = clampi(kitNo, 0, 14 + lib.nKits);
	dsp->c.bpm = clampf(dsp->c.bpm, 40.f, 240.f);
	for (int r = 0; r < ROWS; r++)
		row[r].slot = (int8_t) clampi(row[r].slot, 0, SLOTS - 1), row[r].bars = (uint8_t) clampi(row[r].bars, 1, 32);
	for (uint8_t& m : model)
		m &= 7;
	for (int t = 0; t < 3; t++)
		sendSound(t);
	for (int v = 0; v < NUM_KIT; v++) {
		Kp k;
		io.v(k);
		if (!io.ok)
			break;
		KitPar& p = dsp->kit[v];
		p.level = k.level, p.tune = k.tune, p.decay = k.decay, p.start = k.start, p.drive = k.drive, p.bits = k.bits, p.cut = k.cut, p.pan = k.pan, p.random = k.random, p.chance = k.chance;
		p.repType = k.repType, p.repGrid = k.repGrid, p.mute = k.mute, p.solo = k.solo;
		p.have = p.have ? 1 : 0;
		k.path[99] = 0;
		int f = k.path[0] ? lib.find(k.path) : -1;
		if (f >= 0)
			addJob(J_KIT, v, 0, f);
		else
			addJob(J_SPLIT, v, 0, clampi((int) k.seed, 0, 9999));
	}
	for (int& p : kPad)
		p = -1;
	kCur = kNext = kPrev[0] = kPrev[1] = -1;
	int missing = 0, sl = 0;
	for (int p = 0; p < 9; p++) {
		Lp k;
		io.v(k);
		if (!io.ok || !k.has)
			continue;
		k.path[99] = 0;
		int f = lib.find(k.path);
		if (f < 0) {
			missing++;
			continue;
		}
		addJob(J_LOOP, sl++, p < 8 ? 2 + p : 10, f, k.from);
	}
	for (int b = 0; b < 8; b++) {
		Bp k;
		io.v(k);
		if (!io.ok || !k.has) {
			br[b].ok = false;
			continue;
		}
		k.path[99] = 0;
		int f = k.path[0] ? lib.find(k.path) : -1;
		if (f >= 0)
			addJob(J_BREAK, b, 0, f);
		else
			addJob(J_MADE, b, 0, k.made & 1023), missing += k.path[0] != 0;
	}
	slotSel = i;
	songMode = false;
	touch();
	if (missing)
		say("LOADED %d, %d FILES GONE", i + 1, missing);
	else
		say(io.ok ? "LOADED %d" : "LOADED %d IN PART", i + 1);
	return true;
}
} // namespace gp
