// SPDX-License-Identifier: GPL-3.0-only
#include "Dsp.hpp"

#ifdef GP_SMALL // test/m4.cpp: where the time goes
extern "C" uint32_t gpT[16];
#define TICK (*(volatile uint32_t*) 0xE000E018)
static uint32_t gpL;
#define GP_T(i) (gpT[i] += (gpL - TICK) & 0xffffff, gpL = TICK)
#else
#define GP_T(i)
#endif
namespace gp {
using namespace gfm;
using hh::hash01;

static inline int mini(int a, int b) { return a < b ? a : b; }
static inline int maxi(int a, int b) { return a > b ? a : b; }
static inline float cub(float x) { return x * x; }
static const float I16 = 1.f / 32768.f;
static inline int16_t pack(float x) {
#if defined(__ARM_FEATURE_SAT)
	int32_t v = (int32_t) (x * 32767.f), o;
	__asm("ssat %0, #16, %1" : "=r"(o) : "r"(v));
	return (int16_t) o;
#else
	return (int16_t) (clampf(x, -1.f, 1.f) * 32767.f);
#endif
}

void Stereo2::set(float fc, float q) {
	float x = PI * clampf(fc, 16.f, 0.42f * SR) / SR;
	g = x * (1.f + x * x * (0.33333f + x * x * 0.13333f));
	if (fc > 0.25f * SR)
		g = std::tan(x);
	k = 1.f / q;
	h = 1.f / (1.f + g * (g + k));
}

void Dsp::init(Big* b) {
	big = b;
	memset(b, 0, sizeof *b);
	memset(rv, 0, sizeof rv);
	memset(snd, -1, sizeof snd);
	mel.cap = 3, pad.cap = 4, pluck.cap = 1;
	kLo.set(250.f, 0.7f), kHi.set(2500.f, 0.7f), isoL.set(250.f, 0.7f), isoH.set(2500.f, 0.7f);
	rng.seed(4711);
}
bool Dsp::push(int t, int a, int b, float v) {
	uint8_t n = (uint8_t) ((cmdW + 1) & 31);
	if (n == cmdR)
		return false;
	cmd[cmdW].t = (uint8_t) t, cmd[cmdW].a = (uint8_t) a, cmd[cmdW].b = (int8_t) b, cmd[cmdW].v = v;
	__asm volatile("" ::: "memory");
	cmdW = n;
	return true;
}

// ------------------------------------------------------------------------------------------------ a loop
void LoopPlayer::stop() {
	for (Head& x : h)
		if (x.g > 0.f)
			x.dg = -1.f / 128.f;
	on = false;
}
void LoopPlayer::go(float src, float speed, int len, bool glue, float decay) {
	Head& o = h[cur];
	int32_t inc = (int32_t) (clampf(speed, -8.f, 8.f) * 65536.f);
	if (glue && on && o.dg >= 0.f && o.left > 0) {
		float at = (float) (int32_t) (o.p >> 16) - (float) l.start;
		if (std::fabs(at - src) < 280.f && (o.inc ^ inc) >= 0) {
			o.inc = inc, o.left = len + 64;
			return;
		}
	}
	if (o.g > 0.f)
		o.dg = -1.f / 96.f;
	cur ^= 1;
	Head& n = h[cur];
	n.p = (int64_t) (int32_t) ((float) l.start + (src < 0.f ? 0.f : src)) << 16;
	n.inc = inc, n.left = len, n.g = 0.f, n.dg = 1.f / 24.f, n.amp = 1.f, n.ampK = decay;
	on = true;
}
void LoopPlayer::render(float* L, float* R) {
	if (!l.d)
		return;
	for (Head& x : h) {
		if (x.g <= 0.f && x.dg <= 0.f)
			continue;
		const int16_t* d = l.d;
		int32_t top = (int32_t) l.total - 2;
		bool st = l.ch == 2;
		int64_t p = x.p;
		float g = x.g, amp = x.amp;
		for (int i = 0; i < BLOCK; i++) {
			int32_t k = (int32_t) (p >> 16);
			if (k < 0 || k > top) {
				g = 0.f, x.dg = 0.f;
				break;
			}
			float f = (float) (int32_t) (p & 0xffff) * (1.f / 65536.f);
			g += x.dg;
			if (g >= 1.f)
				g = 1.f, x.dg = 0.f;
			else if (g <= 0.f) {
				g = 0.f, x.dg = 0.f;
				break;
			}
			amp *= x.ampK;
			float e = g * amp * I16;
			if (st) {
				const int16_t* q = d + 2 * k;
				float a = q[0], b = q[1];
				L[i] += (a + ((float) q[2] - a) * f) * e;
				R[i] += (b + ((float) q[3] - b) * f) * e;
			} else {
				float a = d[k], y = (a + ((float) d[k + 1] - a) * f) * e;
				L[i] += y, R[i] += y;
			}
			p += x.inc;
			if (--x.left == 0)
				x.dg = -1.f / 96.f;
		}
		x.p = p, x.g = g, x.amp = amp;
	}
}

// ------------------------------------------------------------------------------------------------ the sequencer
bool Dsp::held(int row) const { return (c.mute >> row & 1) || (cur && (cur->mute >> row & 1)); }

void Dsp::queue(int kind, int idx, float off, int extra, const int8_t* p, int np, float vel, float len, int subs, bool acc, bool slide, float ch, int cond, int st) {
	if ((cond == 1 && !(cycle & 1)) || (ch < 1.f && rng.uni() >= ch))
		return;
	float P = period(), sw = st & 1 ? 2.f * c.swing - 1.f : 0.f;
	int d = maxi(0, extra + (int) ((sw + off) * P));
	int rep = 0;
	if (kind == 0) {
		const KitPar& k = kit[KIT_OF[idx]];
		static const int GR[6] = {2, 3, 4, 6, 8, 2};
		if (k.repType && rng.uni() < k.chance)
			rep = k.repType, subs = GR[clampf((float) k.repGrid, 0.f, 4.f) >= 0.f ? mini(maxi(k.repGrid, 0), 4) : 0];
	}
	subs = mini(maxi(subs, 1), 8);
	for (int k = 0; k < subs && nPend < 96; k++) {
		Pend& q = pend[nPend++];
		q.delay = d + (int) ((float) k * P / (float) subs);
		q.kind = (uint8_t) kind, q.idx = (uint8_t) idx, q.acc = kind == 0 ? (uint8_t) rep : acc, q.slide = kind == 0 ? (uint8_t) k : slide;
		for (int j = 0; j < 4; j++)
			q.pitch[j] = p && j < np ? p[j] : (int8_t) -1;
		q.vel = kind == 0 && !rep ? vel * (1.f - 0.12f * (float) (subs - 1 - k)) : vel;
		q.len = len;
	}
}
void Dsp::onStep() {
	bool first = step < 0;
	int s = first ? 0 : (step + 1) & 63;
	if (!first && s == 0)
		cycle++;
	Bar* n = next;
	if (n && (!nextAtBar || (s & 15) == 0)) {
		cur = n;
		next = nullptr;
		barsTaken = barsTaken + 1;
	}
	step = s;
	if (recArm && (s & 15) == 0)
		recArm = false;
	const Bar* b = cur;
	if (!b)
		return;
	bool song = nextAtBar;
	int i = song ? b->off + (s & 15) : s, P = (int) period();
	loopStep = song ? b->kisteStep + (s & 15) : cycle * 64 + s;
	bool barStart = (s & 15) == 0, barEnd = (s & 15) == 15;
	int nx = (i + 1) & 63;
	const hh::Render& r = b->r;
	for (int pass = 0; pass < 2; pass++) { // the step's own events, then the early ones of the next step
		int at = pass ? nx : i, ex = pass ? P : 0;
		if (pass && song && barEnd)
			break;
		auto take = [&](float off) { return pass ? off < 0.f : off >= 0.f || first || (song && barStart); };
		auto of = [&](float off) { return !pass && off < 0.f ? 0.f : off; };
		for (int v = 0; v < hh::DRUMS; v++) {
			const hh::Hit& h = r.drum[v][at];
			if (h.vel > 0.f && take(h.off))
				queue(0, v, of(h.off), ex, nullptr, 0, h.vel, 0.f, h.ratchet, false, false, h.chance, h.cond, at);
		}
		const hh::Note& bn = r.bass[at];
		if (bn.pitch >= 0 && take(bn.off))
			queue(1, 0, of(bn.off), ex, &bn.pitch, 1, bn.vel, bn.len, 1, bn.acc, bn.slide, bn.chance, bn.cond, at);
		const hh::Note& mn = r.mel[at];
		if (mn.pitch >= 0 && take(mn.off))
			queue(2, 0, of(mn.off), ex, &mn.pitch, 1, mn.vel, mn.len, 1, mn.acc, mn.slide, mn.chance, mn.cond, at);
		const hh::PadEv& pe = r.pad[at];
		if (pe.pitch[0] >= 0 && take(pe.off))
			queue(3, 0, of(pe.off), ex, pe.pitch, 4, pe.vel, pe.len, 1, false, false, pe.chance, pe.cond, at);
	}
	kisteStep(*b, barStart || first);
	breakStep(*b, first);
}
void Dsp::hit(int k, float vel) {
	if (kit[k].mute)
		return;
	bool solo = false;
	for (const KitPar& q : kit)
		solo |= q.solo;
	const KitPar& p = kit[k];
	if ((solo && !p.solo) || !p.have)
		return;
	int v = p.random > 0.f && p.have > 1 && rng.uni() < p.random ? 1 + rng.below(p.have - 1) : 0;
	const Smp& s = p.s[v];
	if (!s.d || s.n < 4)
		return;
	if (kv[k].d)
		ghost[k] = kv[k], ghost[k].gk = 0.985f;
	if (k == K_CH && kv[K_OH].d)
		kv[K_OH].gk = 0.992f;
	KitVoice& x = kv[k];
	x = KitVoice();
	x.i = (uint32_t) (p.start * 0.9f * (float) s.n);
	x.inc = (uint32_t) (s.rate / SR * std::exp2(p.tune / 12.f) * 65536.f);
	x.n = s.n - 2;
	x.g = vel * cub(p.level) * 1.35f;
	x.gk = p.decay > 0.99f ? 1.f : std::exp(-1.f / (0.012f * std::exp2(p.decay * 6.5f) * SR));
	x.gl = p.pan > 0.f ? 1.f - p.pan : 1.f, x.gr = p.pan < 0.f ? 1.f + p.pan : 1.f;
	x.drv = p.drive, x.cut = p.cut;
	x.lpk = p.cut > 0.99f ? 1.f : 1.f - std::exp(-2.f * PI * 60.f * std::exp2(p.cut * 8.2f) / SR);
	x.bits = p.bits < 0.02f ? 0 : 1 + (int) (p.bits * 15.f);
	x.d = s.d;
	kitGlow[k] = 255;
	if (k == K_KICK)
		duckEnv = 1.f;
}
void Dsp::trackOff(int t) {
	if (t == 0)
		beben.off(-1), pluck.off(-1);
	else if (t == 1)
		mel.off(-1);
	else
		pad.off(-1);
	for (int8_t& n : snd[t])
		n = -1;
	gate[t] = 0;
}
void Dsp::fire(const Pend& p) {
	if (p.kind == 0) {
		int k = KIT_OF[p.idx];
		if (held(rowOfKit(k)) || (c.replace && cur && cur->brk.d))
			return;
		float save = kit[k].tune, vel = p.vel;
		if (p.acc == 2)
			kit[k].tune += 2.f * p.slide;
		else if (p.acc == 3)
			kit[k].tune -= 2.f * p.slide;
		else if (p.acc == 4)
			vel *= std::pow(0.72f, (float) p.slide);
		hit(k, vel);
		kit[k].tune = save;
		return;
	}
	int t = p.kind - 1;
	static const int ROW[3] = {R_BASS, R_MEL, R_PADS};
	if (held(ROW[t]))
		return;
	float P = period();
	if (t == 0) {
		bool sl = p.slide && snd[0][0] >= 0;
		if (bassPluck) {
			if (!sl)
				pluck.off(-1);
			pluck.on(p.pitch[0], p.vel, false);
		} else {
			if (!sl)
				beben.off(-1);
			beben.on(p.pitch[0], p.vel, p.acc, sl);
		}
	} else if (t == 1) {
		bool sl = p.slide && snd[1][0] >= 0;
		if (!sl)
			mel.off(-1);
		mel.on(p.pitch[0], p.vel, sl);
	} else {
		pad.off(-1);
		for (int k = 0; k < mini(4, c.voiceCap); k++)
			if (p.pitch[k] >= 0)
				pad.on(p.pitch[k], p.vel, false);
	}
	for (int k = 0; k < 4; k++)
		snd[t][k] = p.pitch[k];
	gate[t] = maxi(200, (int) (p.len * P) - 88);
}
void Dsp::doCmd(const Cmd& m) {
	switch (m.t) {
		case CM_HIT: hit(m.a, m.v); break;
		case CM_NOTE: {
			Pend p = {};
			p.kind = (uint8_t) (m.a + 1), p.vel = m.v, p.len = 400.f;
			p.pitch[0] = m.b, p.pitch[1] = p.pitch[2] = p.pitch[3] = -1;
			if (m.a == 2 && m.b >= 0) { // PADS: one more voice of the chord played by hand
				pad.on(m.b, m.v, false);
				gate[2] = (int) (400.f * period());
			} else
				fire(p);
			break;
		}
		case CM_OFF:
			if (m.a == 2 && m.b >= 0)
				pad.off(m.b);
			else
				trackOff(m.a);
			break;
		case CM_CHOP: // a slice of the break by hand
			if (cur && cur->brk.d) {
				const Loop& l = cur->brk;
				if (bp.l.d != l.d)
					bp.stop(), bp.l = l;
				float per = (float) l.n / (float) (l.bars * 16);
				float sp = l.rate / SR * std::exp2(c.bPitch / 12.f);
				bp.go(m.v * per, sp, (int) (per * (float) maxi(1, l.bars * 16 / 16) / sp), false);
				brkStep = (int) m.v;
			}
			break;
		case CM_PLAY:
			step = -1, phase = 0.f, cycle = 0, nPend = 0, brkCnt = 0;
			wasRep = false;
			playing = true;
			break;
		case CM_STOP:
			playing = false, nPend = 0, step = -1;
			for (int t = 0; t < 3; t++)
				trackOff(t);
			kp.stop(), bp.stop(), bp2.stop();
			break;
		case CM_KISTE: // KISTE heard without PLAY
			if (cur && cur->kiste.d) {
				kp.stop(), kp.l = cur->kiste;
				kp.go(0.f, kp.l.rate / SR, (int) ((float) kp.l.n * SR / kp.l.rate), false);
			}
			break;
		case CM_KSTOP: kp.stop(); break;
		default: break;
	}
}

// ------------------------------------------------------------------------------------------------ KISTE
void Dsp::kisteStep(const Bar& b, bool barStart) {
	(void) barStart;
	const Loop& l = b.kiste;
	if (!l.d || held(R_KISTE) || !(b.kGate >> (step & 15) & 1)) {
		kp.stop();
		return;
	}
	if (kp.l.d != l.d || kp.l.start != l.start || kp.l.n != l.n) {
		if (kp.l.d != l.d) { // another record: the old one cannot ring on (one buffer a player)
			kp.h[0].g = kp.h[1].g = 0.f, kp.h[0].dg = kp.h[1].dg = 0.f;
			kp.on = false;
		}
		kp.l = l;
	}
	int steps = l.bars * 16;
	float P = period(), per = (float) l.n / (float) steps;
	float s = std::fmod((float) loopStep * c.kSpeed, (float) steps);
	float src = s * per + c.kOffset * (float) l.n;
	if (src >= (float) l.n)
		src -= (float) l.n;
	kPos = src / (float) l.n;
	bool slice = c.kSlice || std::fabs(c.kPitch) > 0.05f;
	if (!slice) {
		float sp = per * c.kSpeed / P;
		if (c.kRev)
			kp.go((float) l.n - 1.f - src, -sp, (int) P, true);
		else
			kp.go(src, sp, (int) P, true);
	} else if ((step & 1) == 0 || !kp.on) {
		float sp = l.rate / SR * std::exp2(c.kPitch / 12.f), piece = 2.f * per * c.kSpeed;
		int len = mini((int) (2.f * P), (int) (piece / sp));
		if (c.kRev)
			kp.go((float) l.n - 1.f - src, -sp, len, false);
		else
			kp.go(src, sp, len, true);
	}
}
void Dsp::kisteFx(float* L, float* R) {
	float gl = c.kKill & 1 ? 0.f : cub(c.kLow), gm = c.kKill & 2 ? 0.f : cub(c.kMid), gh = c.kKill & 4 ? 0.f : cub(c.kHigh);
	bool eq = gl != 1.f || gm != 1.f || gh != 1.f, flt = std::fabs(c.kFilter) > 0.03f, drv = c.kDrive > 0.02f;
	if (flt)
		kDj.set(c.kFilter < 0.f ? 18000.f * std::exp2(c.kFilter * 7.2f) : 20.f * std::exp2(c.kFilter * 7.5f), 1.1f);
	float dg = 1.f + 6.f * cub(c.kDrive), dm = 1.f / (1.f + 1.8f * c.kDrive);
	float* X[2] = {L, R};
	for (int s = 0; s < 2; s++) {
		float* x = X[s];
		for (int i = 0; i < BLOCK; i++) {
			float y = x[i], lp, hp;
			if (eq) {
				float lo, hi, d;
				kLo.run(s, y, lo, d), kHi.run(s, y, d, hi);
				y = lo * gl + hi * gh + (y - lo - hi) * gm;
			}
			if (flt) {
				kDj.run(s, y, lp, hp);
				y = c.kFilter < 0.f ? lp : hp;
			}
			if (drv)
				y = sat(y * dg) * dm;
			x[i] = y;
		}
	}
	if (c.kVinyl > 0.02f && kp.on)
		for (int i = 0; i < BLOCK; i++) {
			float n = noise.next();
			if (n > 0.9997f)
				crackle = 0.5f * noise.next();
			crackle *= 0.8f;
			float y = c.kVinyl * (0.012f * n + 0.5f * crackle);
			L[i] += y, R[i] += y;
		}
}

// ------------------------------------------------------------------------------------------------ BREAK
void Dsp::breakStep(const Bar& b, bool force) {
	const Loop& l0 = b.brk;
	brkCnt++;
	if (!l0.d || held(R_BREAK) || !(b.bGate >> (step & 15) & 1)) {
		bp.stop(), bp2.stop(), wasRep = false;
		return;
	}
	auto use = [](LoopPlayer& p, const Loop& l) {
		if (p.l.d != l.d)
			p.h[0].g = p.h[1].g = 0.f, p.h[0].dg = p.h[1].dg = 0.f, p.on = false;
		p.l = l;
	};
	use(bp, l0);
	int all = l0.bars * 16, last = maxi(4, ((int) (c.bB * (float) all + 0.5f)) & ~3);
	int s = (int) ((uint32_t) loopStep % (uint32_t) last);
	int rot = (int) (c.bA * (float) (all - 1));
	uint32_t round = (uint32_t) loopStep / (uint32_t) last;
	int src = (s + rot) % all;
	if (c.bRevPat)
		src = all - 1 - src;
	int inBar = src & 15, bar = src & ~15;
	auto kind = [&](int k) { return c.bKind[k & 63]; };
	if (c.bRearr >= 0) {
		int q = inBar / 4, i = inBar % 4, m = inBar;
		static const int BO[8] = {0, 1, 2, 3, 4, 3, 2, 1};
		switch (c.bRearr) {
			case RA_MIRROR: m = q * 4 + 3 - i; break;
			case RA_BOUNCE: m = (inBar / 8) * 8 + BO[inBar % 8]; break;
			case RA_HALVES: m = (inBar + 8) % 16; break;
			case RA_THREES: m = (inBar / 8) * 8 + (inBar % 8) % 3; break;
			case RA_SNARES:
			case RA_KICKS: {
				int bit = c.bRearr == RA_SNARES ? 2 : 1, at[16], n = 0;
				for (int k = 0; k < 16; k++)
					if (kind(bar + k) & bit)
						at[n++] = k;
				if (!n)
					at[n++] = bit == 2 ? 4 : 0, at[n++] = bit == 2 ? 12 : 8;
				m = (at[q % n] + i) % 16;
				break;
			}
			case RA_SKIP: m = (2 * inBar) % 16; break;
			default:
				if (inBar == 0 || force)
					for (int k = 7; k > 0; k--) {
						int j = rng.below(k + 1), t = scat[k];
						scat[k] = scat[j], scat[j] = t;
					}
				m = scat[inBar / 2] * 2 + (inBar & 1);
				break;
		}
		src = bar + m;
	}
	auto same = [&](int from, float r) { // another 16th of the same kind
		int want = kind(from) & 3 ? kind(from) & 3 : 4, n = 0, at[64];
		for (int k = 0; k < all && k < 64; k++)
			if (k != from && (kind(k) & want))
				at[n++] = k;
		return n ? at[(int) (r * (float) n) % n] : from;
	};
	if (c.bVary && (kind(src) & 2) && hash01(c.bSeed, (uint32_t) s, round + 5u) < 0.6f)
		src = same(src, hash01(c.bSeed + 3u, (uint32_t) s, round));
	if (c.bShuffle > 0.f && hash01(c.bSeed + 11u, (uint32_t) s, 1u) < c.bShuffle * 0.8f)
		src = same(src, hash01(c.bSeed + 12u, (uint32_t) s, 2u));
	int stut = 0;
	bool rev = c.bGest >> G_REVERSE & 1, gap = false;
	if (c.bStutter > 0.f && hash01(c.bSeed + 21u, (uint32_t) s, 3u) < c.bStutter * 0.7f)
		stut = 2 + (int) (hash01(c.bSeed + 22u, (uint32_t) s, 3u) * 2.99f);
	if (c.bCut > 0.f && hash01(c.bSeed + 31u, (uint32_t) (s / 4), round) < c.bCut * 0.8f) { // AUTO-CUT, a beat at a time
		int op = (int) (hash01(c.bSeed + 32u, (uint32_t) (s / 4), round) * 4.f);
		if (op == 0)
			src = (src + all - 4) % all;
		else if (op == 1)
			stut = 2;
		else if (op == 2)
			rev = true;
		else
			gap = (s & 3) == 3, src = (src & ~3) | (s & 1);
	}
	if (c.bGest >> G_LOOP & 1) { // the beat before, again and again
		if (loopFrom < 0)
			loopFrom = ((src & ~3) + all - 4) % all;
		src = loopFrom + (s & 3);
	} else
		loopFrom = -1;
	brkStep = src;
	// two breaks in one: MORPH says how often the other one plays
	bool other = b.brk2.d && c.bMorph > 0.f && hash01(c.bSeed + 41u, (uint32_t) (s / 2), 9u) < c.bMorph;
	const Loop& l = other ? b.brk2 : l0;
	int steps = l.bars * 16;
	float P = period(), per = (float) l.n / (float) steps;
	bool half = c.bGest >> G_HALF & 1;
	float at = half ? (float) ((src & ~7) % steps) + 0.5f * (float) (s & 7) : (float) (src % steps);
	bool free = std::fabs(c.bPitch) > 0.05f;
	float sp = free ? l.rate / SR * std::exp2(c.bPitch / 12.f) : per / P;
	int len = free ? mini((int) P, (int) (per / sp)) : (int) P;
	if (half)
		sp *= 0.5f, len = (int) P;
	float dk = c.bDecay > 0.98f ? 1.f : std::exp(-1.f / (0.01f * std::exp2(c.bDecay * 5.f) * SR));
	LoopPlayer &p = other ? bp2 : bp, &q = other ? bp : bp2;
	if (other)
		use(bp2, l);
	if (q.on)
		q.stop();
	bool roll = c.bRoll || c.bRepeat >= 0;
	if (roll) {
		if (!wasRep) {
			wasRep = true, repFrom = src, repN = 0, repT = 0.f, repLen = 0.f, repPan = 0.f;
			p.go(at * per, sp, (int) (P * 4.f), false);
		}
		return;
	}
	wasRep = false;
	if (c.bGest >> G_TAPE & 1) {
		p.h[p.cur].left = 0x7fffffff;
		if (tapeV <= 0.f || p.on)
			return; // it runs down in render()
	}
	if (gap) {
		p.stop();
		return;
	}
	if (stut) {
		repFrom = src, repLen = P / (float) stut, repT = 0.f, repN = -stut; // so many in this step
		p.go(at * per, sp, (int) repLen, false, dk);
		return;
	}
	repN = 0;
	if (rev) { // the beat backwards
		if ((s & 3) == 0 || !p.on || p.h[p.cur].inc > 0)
			p.go(((float) ((src & ~3) % steps) + 4.f - (float) (s & 3)) * per - 1.f, -sp, (int) (P * (float) (4 - (s & 3))), false);
		return;
	}
	p.go(at * per, sp, len, dk == 1.f, dk);
}
void Dsp::breakFx(float* L, float* R) {
	float P = period(), barK = (float) BLOCK / (16.f * P);
	auto ramp = [&](int g, float& a) { a = c.bGest >> g & 1 ? clampf(a + barK, 0.f, 1.f) : clampf(a - 6.f * barK, 0.f, 1.f); };
	ramp(G_LP, lpAmt), ramp(G_HP, hpAmt);
	auto filt = [&](Stereo2& f, bool hp) {
		for (int i = 0; i < BLOCK; i++) {
			float a, b;
			f.run(0, L[i], a, b), L[i] = hp ? b : a;
			f.run(1, R[i], a, b), R[i] = hp ? b : a;
		}
	};
	if (lpAmt > 0.f)
		bLp.set(18000.f * std::exp2(-7.2f * lpAmt), 1.3f), filt(bLp, false);
	if (hpAmt > 0.f)
		bHp.set(25.f * std::exp2(7.6f * hpAmt), 1.3f), filt(bHp, true);
	if (std::fabs(c.bFilter) > 0.03f)
		bDj.set(c.bFilter < 0.f ? 18000.f * std::exp2(c.bFilter * 7.2f) : 20.f * std::exp2(c.bFilter * 7.5f), 1.1f), filt(bDj, c.bFilter > 0.f);
	bool gate_ = c.bGest >> G_GATE & 1;
	if (gate_ || gateG < 1.f) {
		float len = P * clampf(c.bRate, 0.25f, 2.f);
		for (int i = 0; i < BLOCK; i++) {
			if ((gateT += 1.f) >= len)
				gateT -= len;
			float tg = !gate_ || gateT < 0.5f * len ? 1.f : 0.f;
			gateG += clampf(tg - gateG, -0.015f, 0.015f);
			L[i] *= gateG, R[i] *= gateG;
		}
	}
	float dr = c.bDrive + 0.6f * c.bPunch;
	if (dr > 0.02f) {
		float dg = 1.f + 5.f * cub(c.bDrive) + 1.5f * c.bPunch, dm = 1.f / (1.f + 1.4f * c.bDrive);
		for (int i = 0; i < BLOCK; i++)
			L[i] = sat(L[i] * dg) * dm, R[i] = sat(R[i] * dg) * dm;
	}
	if (wasRep && c.bRepeat == RP_PAN && repN > 0) {
		bool left = repN & 1;
		for (int i = 0; i < BLOCK; i++)
			L[i] *= left ? 1.3f : 0.15f, R[i] *= left ? 0.15f : 1.3f;
	}
	if (rec && !recArm) {
		int16_t* d = rec;
		for (int i = 0; i < BLOCK && recN < recLen; i++)
			d[recN] = pack(0.5f * (L[i] + R[i])), recN = recN + 1;
	}
}

// ------------------------------------------------------------------------------------------------ the DJ pads
void Dsp::dj(float* L, float* R, float* toEcho) {
	float P = period();
	int16_t *bl = big->dj[0], *br = big->dj[1];
	const int M = Big::DJN - 1;
	for (int g = 0; g < NUM_DJ; g++)
		if ((c.dj >> g & 1) && !(djWas >> g & 1))
			djFrom[g] = dw, djT[g] = 0, djPos[g] = 0.f;
	djWas = c.dj;
	bool lo = c.dj >> DJ_LOW & 1, hi = c.dj >> DJ_HIGH & 1;
	float k = (float) BLOCK / (8.f * P);
	lowAmt = clampf(lowAmt + (lo ? k : -4.f * k), 0.f, 1.f), highAmt = clampf(highAmt + (hi ? k : -4.f * k), 0.f, 1.f);
	if (lowAmt > 0.f)
		dLo.set(20.f * std::exp2(6.2f * lowAmt), 0.9f);
	if (highAmt > 0.f)
		dHi.set(18000.f * std::exp2(-6.2f * highAmt), 0.9f);
	bool idle = !c.dj && lowAmt <= 0.f && highAmt <= 0.f;
	for (float m : djMix)
		idle &= m <= 0.f;
	if (idle) { // only the memory for the next one
		for (int i = 0; i < BLOCK; i++) {
			bl[dw] = pack(L[i] * 0.5f), br[dw] = pack(R[i] * 0.5f);
			dw = (dw + 1) & M;
			toEcho[i] = 0.f;
		}
		return;
	}
	static const float LEN[NUM_DJ] = {0, 4.f, 2.f, 1.f, 16.f, 6.f, 0, 0};
	for (int i = 0; i < BLOCK; i++) {
		float l = L[i], r = R[i];
		bl[dw] = pack(l * 0.5f), br[dw] = pack(r * 0.5f);
		auto rd = [&](float at, float& a, float& b) {
			int q = (int) at;
			float f = at - (float) q;
			a = 2.f * I16 * ((float) bl[q & M] + ((float) bl[(q + 1) & M] - (float) bl[q & M]) * f);
			b = 2.f * I16 * ((float) br[q & M] + ((float) br[(q + 1) & M] - (float) br[q & M]) * f);
		};
		for (int g = DJ_ST4; g <= DJ_SPIN; g++) {
			bool on = c.dj >> g & 1;
			djMix[g] += clampf((on ? 1.f : 0.f) - djMix[g], -1.f / 160.f, 1.f / 160.f);
			if (djMix[g] <= 0.f)
				continue;
			float a = l, b = r, len = LEN[g] * P;
			int t = djT[g]++;
			if (g <= DJ_ST16) {
				int n = maxi(64, (int) len);
				if (t >= n) { // the first pass is live, then it comes again
					int ph = t % n;
					float e = clampf((float) mini(ph, n - ph) * (1.f / 90.f), 0.f, 1.f);
					rd((float) ((djFrom[g] + ph) & M), a, b);
					a *= e, b *= e;
				}
			} else if (g == DJ_TAPE) {
				float v = clampf(1.f - (float) t / len, 0.f, 1.f);
				rd((float) djFrom[g] + djPos[g], a, b);
				djPos[g] += v;
				float e = clampf(v * 6.f, 0.f, 1.f);
				a *= e, b *= e;
			} else {
				float x = clampf((float) t / len, 0.f, 1.f);
				djPos[g] += 1.f + 2.5f * x;
				rd((float) djFrom[g] + (float) Big::DJN - djPos[g], a, b);
				float e = (1.f - x) * clampf((float) t * (1.f / 60.f), 0.f, 1.f);
				a *= e, b *= e;
			}
			l += (a - l) * djMix[g], r += (b - r) * djMix[g];
		}
		dw = (dw + 1) & M;
		float x, y;
		if (lowAmt > 0.f)
			dLo.run(0, l, x, y), l = y, dLo.run(1, r, x, y), r = y;
		if (highAmt > 0.f)
			dHi.run(0, l, x, y), l = x, dHi.run(1, r, x, y), r = x;
		djMix[DJ_ECHO] += clampf((c.dj & 1 ? 1.f : 0.f) - djMix[DJ_ECHO], -1.f / 400.f, 1.f / 400.f);
		toEcho[i] = 0.5f * (l + r) * djMix[DJ_ECHO] * (djT[DJ_ECHO] < (int) (4.f * P) ? 1.f : 0.f);
		if (djMix[DJ_ECHO] > 0.f)
			djT[DJ_ECHO]++;
		L[i] = l * (1.f - djMix[DJ_ECHO]), R[i] = r * (1.f - djMix[DJ_ECHO]);
	}
}

// ------------------------------------------------------------------------------------------------ the colour of the mix
void Dsp::color(float* L, float* R) {
	float a = c.colorAmt;
	lfo = wrap(lfo + (float) BLOCK * 0.35f / SR);
	switch (c.color) {
		case C_VINYL:
		case C_TAPE: {
			// wow through a short line, the top rolled off, a little drive; vinyl: crackle
			int16_t *dl = big->cho[0], *dr = big->cho[1];
			bool v = c.color == C_VINYL;
			wow = wrap(wow + (float) BLOCK * (v ? 0.55f : 0.9f) / SR);
			float d0 = 300.f + a * (v ? 180.f : 60.f) * sin1(wow), k = v ? 0.75f - 0.45f * a : 0.7f - 0.4f * a, dg = 1.f + (v ? 0.6f : 2.2f) * a;
			for (int i = 0; i < BLOCK; i++) {
				dl[cw] = pack(0.5f * L[i]), dr[cw] = pack(0.5f * R[i]);
				float at = (float) cw + 2048.f - d0;
				int q = (int) at;
				float f = at - (float) q;
				float x = 2.f * I16 * ((float) dl[q & 2047] + ((float) dl[(q + 1) & 2047] - (float) dl[q & 2047]) * f);
				float y = 2.f * I16 * ((float) dr[q & 2047] + ((float) dr[(q + 1) & 2047] - (float) dr[q & 2047]) * f);
				cw = (cw + 1) & 2047;
				cz[0] += (x - cz[0]) * k, cz[1] += (y - cz[1]) * k;
				float n = 0.f;
				if (v) {
					n = noise.next();
					if (n > 0.99975f)
						crackle = 0.4f * noise.next();
					crackle *= 0.82f;
					n = a * (0.006f * n + 0.4f * crackle);
				}
				L[i] = sat(cz[0] * dg) / dg * 1.05f + n, R[i] = sat(cz[1] * dg) / dg * 1.05f + n;
			}
			break;
		}
		case C_LOFI: {
			int hold = 1 + (int) (a * 9.f);
			float q = std::exp2(12.f - 7.f * a), iq = 1.f / q;
			for (int i = 0; i < BLOCK; i++) {
				if (++chc >= hold)
					chc = 0, chold[0] = std::floor(L[i] * q + 0.5f) * iq, chold[1] = std::floor(R[i] * q + 0.5f) * iq;
				cz[0] += (chold[0] - cz[0]) * 0.6f, cz[1] += (chold[1] - cz[1]) * 0.6f;
				L[i] = cz[0], R[i] = cz[1];
			}
			break;
		}
		case C_DRIVE: {
			float dg = 1.f + 7.f * a * a, dm = 1.f / (1.f + 2.f * a);
			for (int i = 0; i < BLOCK; i++)
				L[i] = sat(L[i] * dg) * dm, R[i] = sat(R[i] * dg) * dm;
			break;
		}
		case C_CHORUS: {
			int16_t *dl = big->cho[0], *dr = big->cho[1];
			float d0 = 500.f + 220.f * sin1(lfo), d1 = 500.f + 220.f * sin1(lfo + 0.25f), m = 0.7f * a;
			for (int i = 0; i < BLOCK; i++) {
				dl[cw] = pack(0.5f * L[i]), dr[cw] = pack(0.5f * R[i]);
				float p = (float) cw + 2048.f - d0, q = (float) cw + 2048.f - d1;
				int j = (int) p, k = (int) q;
				float f = p - (float) j, e = q - (float) k;
				float x = 2.f * I16 * ((float) dl[j & 2047] + ((float) dl[(j + 1) & 2047] - (float) dl[j & 2047]) * f);
				float y = 2.f * I16 * ((float) dr[k & 2047] + ((float) dr[(k + 1) & 2047] - (float) dr[k & 2047]) * e);
				cw = (cw + 1) & 2047;
				L[i] = L[i] * (1.f - 0.3f * a) + y * m, R[i] = R[i] * (1.f - 0.3f * a) + x * m;
			}
			break;
		}
		case C_PHASER: {
			float w = 0.5f + 0.5f * sin1(lfo), g = 0.92f - 0.75f * w;
			float* X[2] = {L, R};
			for (int s = 0; s < 2; s++)
				for (int i = 0; i < BLOCK; i++) {
					float x = X[s][i], y = x + 0.5f * a * ap[s][3];
					for (int k = 0; k < 4; k++) {
						float o = ap[s][k] - g * y;
						ap[s][k] = y + g * o;
						y = o;
					}
					X[s][i] = x * (1.f - 0.4f * a) + y * 0.6f * a;
				}
			break;
		}
		case C_ISO: { // one knob: the lows go, then the highs
			float gl = a < 0.5f ? a * 2.f : 1.f, gh = a > 0.5f ? (1.f - a) * 2.f : 1.f;
			float* X[2] = {L, R};
			for (int s = 0; s < 2; s++)
				for (int i = 0; i < BLOCK; i++) {
					float x = X[s][i], lo, hi, d;
					isoL.run(s, x, lo, d), isoH.run(s, x, d, hi);
					X[s][i] = x - lo * (1.f - gl) - hi * (1.f - gh);
				}
			break;
		}
		default: break;
	}
}

// ------------------------------------------------------------------------------------------------ a block
void Dsp::render(float* L, float* R) {
	GP_T(15);
	while (cmdR != cmdW) {
		Cmd m = cmd[cmdR];
		cmdR = (uint8_t) ((cmdR + 1) & 31);
		doCmd(m);
	}
	if (!playing && next)
		cur = next, next = nullptr, barsTaken = barsTaken + 1;
	if (playing) {
		phase -= (float) BLOCK;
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
	for (int t = 0; t < 3; t++)
		if (gate[t] > 0 && (gate[t] -= BLOCK) <= 0)
			trackOff(t);
	float P = period();
	// ---- the rows' mutes, without a click
	for (int r = 0; r < NUM_ROWS; r++)
		muteG[r] += clampf((held(r) ? 0.f : 1.f) - muteG[r], -0.12f, 0.12f);

	float xl[NUM_MIX][BLOCK], xr[NUM_MIX][BLOCK], kick[BLOCK];
	memset(xl, 0, sizeof xl), memset(xr, 0, sizeof xr), memset(kick, 0, sizeof kick);
	GP_T(0);
	// ---- the kit
	for (int g = 0; g < 2; g++)
		for (int k = 0; k < NUM_KIT; k++) {
			KitVoice& v = g ? ghost[k] : kv[k];
			if (!v.d)
				continue;
			bool sep = k == K_KICK && c.kickDry;
			float m = muteG[rowOfKit(k)], gl = v.gl * m * I16, gr = v.gr * m * I16;
			float dg = 1.f + 8.f * v.drv * v.drv, dm = 1.f / (1.f + 1.5f * v.drv);
			float q = v.bits ? std::exp2(11.f - 0.55f * (float) v.bits) : 0.f, iq = v.bits ? 1.f / q : 0.f;
			for (int i = 0; i < BLOCK; i++) {
				if (v.i >= v.n || v.g < 1e-4f) {
					v.d = nullptr;
					break;
				}
				float a = v.d[v.i], y = (a + ((float) v.d[v.i + 1] - a) * (float) v.f * (1.f / 65536.f)) * v.g;
				v.f += v.inc, v.i += v.f >> 16, v.f &= 0xffff;
				v.g *= v.gk;
				if (v.bits) {
					if (++v.hc > (v.bits >> 2))
						v.hc = 0, v.hold = std::floor(y * I16 * q + 0.5f) * iq * 32768.f;
					y = v.hold;
				}
				if (v.drv > 0.02f)
					y = sat(y * I16 * dg) * dm * 32768.f;
				if (v.lpk < 1.f)
					v.z += (y - v.z) * v.lpk, y = v.z;
				if (sep)
					kick[i] += y * m * I16;
				else
					xl[X_DRUMS][i] += y * gl, xr[X_DRUMS][i] += y * gr;
			}
		}
	for (uint8_t& g : kitGlow)
		g = (uint8_t) (g > 2 ? g - 2 : 0);
	GP_T(1);
	// ---- the loops
	kp.render(xl[X_KISTE], xr[X_KISTE]);
	kisteFx(xl[X_KISTE], xr[X_KISTE]);
	{
		float mod = 1.f, P0 = P;
		tapeV = c.bGest >> G_TAPE & 1 ? clampf(tapeV - (float) BLOCK / (16.f * P), 0.f, 1.f) : 1.f;
		tuneAmt = c.bGest >> G_TUNE & 1 ? clampf(tuneAmt + (float) BLOCK / (16.f * P), 0.f, 1.f) : 0.f;
		mod = tapeV * (tuneAmt > 0.f ? std::exp2(-tuneAmt) : 1.f);
		if (wasRep && playing) { // ROLL and the REPEAT patterns
			float base = P * c.bRate;
			if (repLen <= 0.f)
				repLen = base;
			repT += (float) BLOCK;
			if (repT >= repLen) {
				repT -= repLen, repN++;
				float len = base, sp = 1.f, am = 1.f;
				int n = mini(repN, 14);
				switch (c.bRepeat) {
					case RP_TRIPLET: len = base * 2.f / 3.f; break;
					case RP_FASTER: len = base * std::pow(0.84f, (float) n); break;
					case RP_SLOWER: len = 0.25f * base * std::pow(1.19f, (float) n); break;
					case RP_FADE: am = std::pow(0.84f, (float) n); break;
					case RP_UP: sp = std::exp2((float) n / 12.f); break;
					case RP_DOWN: sp = std::exp2(-(float) n / 12.f); break;
					default: break;
				}
				repLen = len < 0.12f * P ? 0.12f * P : len;
				LoopPlayer& p = bp.on || !bp2.on ? bp : bp2;
				float per = (float) p.l.n / (float) (p.l.bars * 16);
				p.go((float) (repFrom % (p.l.bars * 16)) * per, sp * per / P, (int) repLen - 64, false);
				p.h[p.cur].amp = am;
			}
		} else if (repN < 0) { // STUTTER within a step
			repT += (float) BLOCK;
			if (repT >= repLen && ++repN < 0) {
				repT -= repLen;
				LoopPlayer& p = bp.on || !bp2.on ? bp : bp2;
				float per = (float) p.l.n / (float) (p.l.bars * 16);
				p.go((float) (repFrom % (p.l.bars * 16)) * per, per / P, (int) repLen, false);
			}
		}
		(void) P0;
		int32_t keep[4] = {bp.h[0].inc, bp.h[1].inc, bp2.h[0].inc, bp2.h[1].inc};
		if (mod != 1.f)
			for (LoopPlayer* p : {&bp, &bp2})
				for (Head& h : p->h)
					h.inc = (int32_t) ((float) h.inc * mod);
		bp.render(xl[X_BREAK], xr[X_BREAK]), bp2.render(xl[X_BREAK], xr[X_BREAK]);
		if (mod != 1.f)
			bp.h[0].inc = keep[0], bp.h[1].inc = keep[1], bp2.h[0].inc = keep[2], bp2.h[1].inc = keep[3];
		breakFx(xl[X_BREAK], xr[X_BREAK]);
	}
	GP_T(2);
	// ---- the synths (one side; both get the same)
	beben.beatSec = 60.f / c.bpm;
	if (bassPluck)
		pluck.render(xl[X_BASS]);
	else
		beben.render(xl[X_BASS]);
	GP_T(3);
	mel.render(xl[X_MEL]);
	GP_T(4);
	pad.render(xl[X_PADS]);
	GP_T(5);
	// ---- the mixer: bus A through the DJ pads, bus B past them
	auto voices = [](const auto& f) {
		bool b = false;
		for (const auto& x : f.v)
			b |= x.busy();
		return b;
	};
	auto runs = [](const LoopPlayer& p) { return p.h[0].g > 0.f || p.h[1].g > 0.f; };
	bool drums = false;
	for (int k = 0; k < NUM_KIT; k++)
		drums |= kv[k].d || ghost[k].d;
	loopTail = runs(bp) || runs(bp2) ? 40 : loopTail ? loopTail - 1 : 0;
	const bool heard[NUM_MIX] = {drums || peak[X_DRUMS] > 0.f, loopTail > 0, (bassPluck ? voices(pluck) : true), voices(mel) || peak[X_MEL] > 1e-4f, voices(pad) || peak[X_PADS] > 1e-4f, runs(kp) || peak[X_KISTE] > 1e-4f};
	float al[BLOCK] = {}, ar[BLOCK] = {}, bl[BLOCK] = {}, br[BLOCK] = {}, sh[BLOCK] = {}, se[BLOCK] = {}, sc[BLOCK] = {};
	static const float MIX[NUM_MIX] = {0.95f, 0.9f, 0.5f, 0.66f, 0.42f, 0.85f};
	static const int ROW[NUM_MIX] = {-1, R_BREAK, R_BASS, R_MEL, R_PADS, R_KISTE};
	duckEnv *= std::exp(-(float) BLOCK / (0.09f * SR));
	lofiC++;
	for (int t = 0; t < NUM_MIX; t++) {
		bool mono = t == X_BASS || t == X_MEL || t == X_PADS;
		if (mono) {
			if (c.lofi >> t & 1) { // a quarter of the rate, 8 bits
				float h = lofiH[t];
				for (int i = 0; i < BLOCK; i++) {
					if ((i & 3) == 0)
						h = std::floor(xl[t][i] * 100.f + 0.5f) * 0.01f;
					xl[t][i] = h;
				}
				lofiH[t] = h;
			}
		}
		float g = MIX[t] * cub(c.level[t]) * 1.5f * (ROW[t] < 0 ? 1.f : muteG[ROW[t]]) * (1.f - c.duck[t] * duckEnv);
		float g0 = sm[t], dgain = (g - g0) * (1.f / BLOCK), hs = c.hall[t], es = c.echo[t], pk = 0.f;
		sm[t] = g;
		bool aBus = c.apply < 0 || c.apply == t, ch = c.chorus >> t & 1;
		float *dl = aBus ? al : bl, *dr = aBus ? ar : br;
		if (!heard[t]) {
			peak[t] *= 0.997f;
			continue;
		}
		if (mono)
			for (int i = 0; i < BLOCK; i++) {
				g0 += dgain;
				float m = xl[t][i] * g0;
				dl[i] += m, dr[i] += m;
				sh[i] += m * hs, se[i] += m * es;
				if (ch)
					sc[i] += m;
				float q = std::fabs(m);
				pk = q > pk ? q : pk;
			}
		else
			for (int i = 0; i < BLOCK; i++) {
				g0 += dgain;
				float l = xl[t][i] * g0, r = xr[t][i] * g0, m = 0.5f * (l + r);
				dl[i] += l, dr[i] += r;
				sh[i] += m * hs, se[i] += m * es;
				if (ch)
					sc[i] += m;
				float q = std::fabs(m);
				pk = q > pk ? q : pk;
			}
		peak[t] = pk > peak[t] ? pk : peak[t] * 0.997f;
	}
	if (c.kickDry) {
		float g = MIX[0] * cub(c.level[0]) * 1.5f;
		for (int i = 0; i < BLOCK; i++)
			bl[i] += kick[i] * g, br[i] += kick[i] * g;
	}
	if (c.chorus && c.color != C_CHORUS && c.color != C_VINYL && c.color != C_TAPE) {
		int16_t *d0 = big->cho[0];
		lfo = wrap(lfo + (float) BLOCK * 0.6f / SR);
		float o0 = 700.f + 250.f * sin1(lfo), o1 = 700.f + 250.f * sin1(lfo + 0.5f);
		for (int i = 0; i < BLOCK; i++) {
			d0[cw] = pack(0.7f * sc[i]);
			float p = (float) cw + 2048.f - o0, q = (float) cw + 2048.f - o1;
			int j = (int) p, k = (int) q;
			float f = p - (float) j, e = q - (float) k;
			bl[i] += I16 * ((float) d0[j & 2047] + ((float) d0[(j + 1) & 2047] - (float) d0[j & 2047]) * f);
			br[i] += I16 * ((float) d0[k & 2047] + ((float) d0[(k + 1) & 2047] - (float) d0[k & 2047]) * e);
			cw = (cw + 1) & 2047;
		}
	}
	GP_T(6);
	float eo[BLOCK];
	dj(al, ar, eo);
	GP_T(7);
	bool eOut = c.dj & 1 || djMix[DJ_ECHO] > 0.f;
	// ---- echo, hall
	{
		float want = clampf(c.echoSteps * P, 64.f, (float) Big::E - 4.f);
		eT = eT <= 0.f ? want : eT + (want - eT) * 0.02f;
		wow = c.color == C_VINYL || c.color == C_TAPE ? wow : wrap(wow + (float) BLOCK * 0.8f / SR);
		float t0 = eT + (c.echoTape ? 90.f * c.echoWow * sin1(wow) + 90.f : 0.f), fb = eOut ? 0.78f : c.echoOn ? 0.92f * c.echoFb : 0.f;
		float tone = 0.12f + 0.8f * cub(c.echoTone), amt = c.echoOn ? 1.4f * c.echoAmt : 0.f, ek = 1.f - c.echoDuck * duckEnv;
		if (eOut && amt < 0.8f)
			amt = 0.8f;
		int16_t *e0 = big->echo[0], *e1 = big->echo[1];
		static const int BASE[4] = {1423, 1637, 1873, 2039};
		int ln[4];
		for (int k = 0; k < 4; k++)
			ln[k] = (int) ((float) BASE[k] * (0.225f + 0.75f * c.hallSize));
		int pre = 1 + (int) (c.hallPre * 3500.f);
		float hd = 0.95f - 0.75f * c.hallDamp, hf = c.freeze ? 0.4995f : 0.5f * c.hallFb, hin = c.freeze || !c.hallOn ? 0.f : 0.5f;
		float hg = c.hallOn || c.freeze ? 2.2f * cub(c.hallAmt) * (1.f - c.hallDuck * duckEnv) : 0.f;
		if (c.freeze)
			hd = 0.98f;
		const int M = Big::E - 1;
		float at = (float) (ew + Big::E) - t0;
		int q = (int) at;
		float f = at - (float) q;
		float a0 = (float) e0[q & M], b0 = (float) e1[q & M], ein = c.echoOn ? 1.f : 0.f, eg = amt * ek;
		float o0 = hz_[0], o1 = hz_[1];
		bool hall = hin > 0.f || hg > 0.f;
		for (int i = 0; i < BLOCK; i += 2) {
			float hs = 0.f, el[2], er[2];
			for (int j = 0; j < 2; j++) {
				q++;
				float a1 = (float) e0[q & M], b1 = (float) e1[q & M];
				float a = I16 * (a0 + (a1 - a0) * f), b = I16 * (b0 + (b1 - b0) * f);
				a0 = a1, b0 = b1;
				float in = se[i + j] * ein + (eOut ? eo[i + j] : 0.f);
				float wa = c.pingpong ? in + fb * b : in + fb * a, wb = c.pingpong ? fb * a : in + fb * b;
				ez[0] += (wa - ez[0]) * tone, ez[1] += (wb - ez[1]) * tone;
				eh[0] += (ez[0] - eh[0]) * 0.02f, eh[1] += (ez[1] - eh[1]) * 0.02f;
				e0[ew] = pack(ez[0] - eh[0]), e1[ew] = pack(ez[1] - eh[1]);
				ew = (ew + 1) & M;
				el[j] = a * eg, er[j] = b * eg;
				hs += sh[i + j] + 0.2f * (el[j] + er[j]);
			}
			float n0 = 0.f, n1 = 0.f;
			if (hall) { // four lines through a Hadamard matrix, at half the rate
				big->pre[pw] = pack(0.5f * hs);
				float x = hin * I16 * (float) big->pre[(pw - pre) & 8191];
				pw = (pw + 1) & 8191;
				for (int k = 0; k < 4; k++)
					rz[k] += (I16 * (float) rv[k][(rw - ln[k]) & 2047] - rz[k]) * hd;
				float s0 = rz[0] + rz[1], s1 = rz[0] - rz[1], s2 = rz[2] + rz[3], s3 = rz[2] - rz[3];
				rv[0][rw] = pack(x + hf * (s0 + s2)), rv[1][rw] = pack(x + hf * (s1 + s3));
				rv[2][rw] = pack(hf * (s0 - s2) - x), rv[3][rw] = pack(hf * (s1 - s3));
				rw = (rw + 1) & 2047;
				n0 = hg * (rz[0] - rz[2]), n1 = hg * (rz[1] - rz[3]);
			}
			al[i] += bl[i] + el[0] + 0.5f * (o0 + n0), ar[i] += br[i] + er[0] + 0.5f * (o1 + n1);
			al[i + 1] += bl[i + 1] + el[1] + n0, ar[i + 1] += br[i + 1] + er[1] + n1;
			o0 = n0, o1 = n1;
		}
		hz_[0] = o0, hz_[1] = o1;
	}
	GP_T(8);
	if (c.color)
		color(al, ar);
	if (std::fabs(c.djFilter) > 0.03f) {
		bool hp = c.djFilter > 0.f;
		mDj.set(hp ? 20.f * std::exp2(c.djFilter * 7.5f) : 18000.f * std::exp2(c.djFilter * 7.2f), 1.1f);
		for (int i = 0; i < BLOCK; i++) {
			float x, y;
			mDj.run(0, al[i], x, y), al[i] = hp ? y : x;
			mDj.run(1, ar[i], x, y), ar[i] = hp ? y : x;
		}
	}
	float wd = 2.f * c.width, vol = cub(c.master) * 1.3f;
	for (int i = 0; i < BLOCK; i++) {
		float m = 0.5f * (al[i] + ar[i]), s = 0.5f * (al[i] - ar[i]) * wd, l = 0.8f * (m + s), r = 0.8f * (m - s);
		float q = std::fabs(l) > std::fabs(r) ? std::fabs(l) : std::fabs(r);
		lim = q > lim ? q : lim * 0.9998f;
		float g = (lim > 0.85f ? 0.85f / lim : 1.f) * vol;
		L[i] = clampf(l * g, -0.99f, 0.99f), R[i] = clampf(r * g, -0.99f, 0.99f);
	}
	GP_T(9);
}
} // namespace gp
