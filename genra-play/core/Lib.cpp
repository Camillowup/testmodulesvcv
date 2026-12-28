// SPDX-License-Identifier: GPL-3.0-only
#include "Lib.hpp"
#include <cctype>

namespace gp {
static void copyName(char* d, const char* s, int cap) {
	int i = 0;
	for (; s[i] && i < cap - 1; i++)
		d[i] = (s[i] >= 32 && s[i] < 127) ? s[i] : '_';
	d[i] = 0;
}
/** Is `w` in `s` (upper case); word: not in the middle of a word. */
static bool has(const char* s, const char* w, bool word = false) {
	size_t n = strlen(w);
	for (const char* p = s; (p = strstr(p, w)); p++) {
		if (!word)
			return true;
		bool a = p == s || !isalpha((unsigned char) p[-1]), b = !isalpha((unsigned char) p[n]);
		if (a && b)
			return true;
	}
	return false;
}
int kindOfName(const char* name) {
	char u[40];
	int i = 0;
	for (; name[i] && i < 39; i++)
		u[i] = (char) toupper((unsigned char) name[i]);
	u[i] = 0;
	if (has(u, "BREAK") || has(u, "DRUM LOOP") || has(u, "DRUMLOOP") || has(u, "DRUM_LOOP") || has(u, "BEAT LOOP") || has(u, "AMEN"))
		return KD_BREAK;
	if (has(u, "LOOP") || has(u, "MUSIC") || has(u, "MUSIK") || has(u, "SONG"))
		return KD_KISTE;
	if (has(u, "KICK") || has(u, "BD", true) || has(u, "KIK") || has(u, "BASSDRUM") || has(u, "BASS DRUM"))
		return K_KICK;
	if (has(u, "SNARE") || has(u, "SD", true) || has(u, "SNR") || has(u, "SN", true))
		return K_SNARE;
	if (has(u, "RIM") || has(u, "SIDESTICK") || has(u, "RS", true))
		return K_RIM;
	if (has(u, "CLAP") || has(u, "CP", true) || has(u, "SNAP"))
		return K_CLAP;
	bool hat = has(u, "HAT") || has(u, "HH", true) || has(u, "HIHAT");
	if (has(u, "OPEN") || has(u, "OH", true) || has(u, "OHH", true) || has(u, "CYM") || has(u, "RIDE") || has(u, "CRASH"))
		return K_OH;
	if (hat || has(u, "CH", true) || has(u, "CHH", true) || has(u, "CLOSED"))
		return K_CH;
	if (has(u, "TOM", true) || has(u, "TOMS", true))
		return K_TOM;
	if (has(u, "PERC") || has(u, "SHAKER") || has(u, "CONGA") || has(u, "BONGO") || has(u, "TAMB") || has(u, "COWBELL") || has(u, "BLOCK") || has(u, "TRIANGLE") || has(u, "CLAVE"))
		return K_PERC;
	return -1;
}

// ------------------------------------------------------------------------------------------------ the scan
void Lib::begin() {
	nf = 0, nd = 1, scan = 0, nFolders = 0, nKits = 0, saves = 0;
	memset(n, 0, sizeof n);
	memset(&d[0], 0, sizeof d[0]);
	d[0].up = -1, d[0].voice = -1;
}
void Lib::add(void* ctx, const char* l, const char* s, int dir, uint32_t cl, uint32_t size) {
	Lib& L = *(Lib*) ctx;
	if (s[0] == '.' || l[0] == '.')
		return;
	const Dir& in = L.d[L.at];
	int k = kindOfName(l);
	if (dir) {
		if (L.nd >= DIRS || in.depth >= 6)
			return;
		char u[12];
		int i = 0;
		for (; l[i] && i < 11; i++)
			u[i] = (char) toupper((unsigned char) l[i]);
		u[i] = 0;
		if (in.depth == 0 && (!strncmp(u, "FIRMWARE", 8) || !strncmp(u, "PROJECTS", 8) || !strncmp(u, "WORKSPACE", 9) || !strncmp(u, "PATCHES", 7) || !strncmp(u, "SYSTEM VOL", 10) || !strncmp(u, "BEATFILL", 8) || !strncmp(u, "MELODYFILL", 10)))
			return;
		Dir& e = L.d[L.nd++];
		memset(&e, 0, sizeof e);
		e.cluster = cl, e.up = (int16_t) L.at, e.depth = (uint8_t) (in.depth + 1), e.flags = in.flags, e.voice = in.voice;
		if (k == KD_KISTE)
			e.flags |= 1;
		else if (k == KD_BREAK)
			e.flags = (uint8_t) ((e.flags | 2) & ~1);
		else if (k >= 0)
			e.voice = (int8_t) k;
		copyName(e.shrt, s, 13), copyName(e.name, l, 24);
		return;
	}
	size_t m = strlen(s);
	if (L.at == 0 && m == 11 && !strncmp(s, "GENRA", 5) && !strcmp(s + 7, ".GPL")) {
		int v = (s[5] - '0') * 10 + s[6] - '0';
		if (v >= 1 && v <= 16)
			L.saves |= (uint16_t) (1u << (v - 1));
		return;
	}
	if (m < 5 || strcmp(s + m - 4, ".WAV") || size < 1000 || L.nf >= FILES)
		return;
	File& f = L.f[L.nf];
	f.cluster = cl, f.size = size, f.dir = (uint16_t) L.at;
	copyName(f.shrt, s, 13), copyName(f.name, l, 24);
	int kind = KD_NONE;
	if ((in.flags & 2) && !(k >= 0 && k < 8 && size < 400000)) // (a kick in "Breakbeat Kits" stays a kick)
		kind = KD_BREAK;
	else if (in.flags & 1)
		kind = KD_KISTE;
	else if (k >= 0)
		kind = k;
	else if (in.voice >= 0)
		kind = in.voice;
	if (kind < 8 && size > 1500000) // too long for a hit
		kind = KD_KISTE;
	if (kind == KD_BREAK && size > 12000000)
		kind = KD_KISTE;
	if (kind == KD_NONE && size > 2500000)
		kind = KD_KISTE;
	f.kind = (uint8_t) kind;
	if (kind != KD_NONE && L.n[kind] < FILES / 2)
		L.of[kind][L.n[kind]++] = (uint16_t) L.nf;
	if (kind == KD_KISTE)
		L.d[L.at].kiste++;
	L.nf++;
}
bool Lib::step() {
	if (scan < 0)
		return false;
	at = scan;
	pl_dir(d[at].cluster, add, this);
	if (++scan >= nd) {
		finish();
		return false;
	}
	return true;
}
void Lib::finish() {
	scan = -1;
	// KISTE's folders: MUSIC and LOOPS first, then by how much is in them
	for (int pass = 0; pass < 2; pass++)
		for (int i = 0; i < nd && nFolders < FOLDERS; i++) {
			int top = i;
			while (top > 0 && d[top].depth > 1)
				top = d[top].up;
			bool own = top > 0 && (kindOfName(d[top].name) == KD_KISTE);
			if (d[i].kiste && own == (pass == 0))
				folder[nFolders++] = (uint16_t) i;
		}
	static uint8_t own[DIRS], sub[DIRS];
	memset(own, 0, sizeof own), memset(sub, 0, sizeof sub);
	for (int i = 0; i < nf; i++)
		if (f[i].kind < 8)
			own[f[i].dir] |= (uint8_t) (1u << f[i].kind);
	auto full = [](int m) { return (m & 1) && (m & 0x0e) && (m & 0x30); };
	for (int i = 1; i < nd; i++)
		if (d[i].up > 0 && !full(own[i]))
			sub[d[i].up] |= own[i];
	for (int i = 1; i < nd && nKits < KITS; i++)
		if (full(own[i] | sub[i]))
			kit[nKits++] = (uint16_t) i;
}
bool Lib::below(int dir, int top) const {
	for (int i = dir, g = 0; i >= 0 && g < 9; i = d[i].up, g++)
		if (i == top)
			return true;
	return false;
}
void Lib::path(int file, char* out, int cap) const {
	int chain[8], c = 0;
	for (int i = f[file].dir; i > 0 && c < 8; i = d[i].up)
		chain[c++] = i;
	int p = 0;
	auto put = [&](const char* s) {
		if (p < cap - 1)
			out[p++] = '/';
		while (*s && p < cap - 1)
			out[p++] = *s++;
	};
	while (c--)
		put(d[chain[c]].shrt);
	put(f[file].shrt);
	out[p] = 0;
}
int Lib::find(const char* want) const {
	const char* tail = strrchr(want, '/');
	if (!tail)
		return -1;
	char b[100];
	for (int i = 0; i < nf; i++)
		if (!strcmp(f[i].shrt, tail + 1)) {
			path(i, b, sizeof b);
			if (!strcmp(b, want))
				return i;
		}
	return -1;
}

// ------------------------------------------------------------------------------------------------ WAV
static uint32_t le32(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t) p[3] << 24; }
bool wavHead(uint32_t cluster, uint32_t size, Wav& w) {
	uint8_t h[24];
	uint32_t got = 0, pos = 12;
	memset(&w, 0, sizeof w);
	if (pl_open(cluster, size) || pl_read(h, 12, &got) || got < 12 || memcmp(h, "RIFF", 4) || memcmp(h + 8, "WAVE", 4))
		return false;
	for (int guard = 0; guard < 40 && pos + 8 <= size; guard++) {
		if (pl_seek(pos) || pl_read(h, 8, &got) || got < 8)
			return false;
		uint32_t n = le32(h + 4);
		if (!memcmp(h, "fmt ", 4)) {
			uint8_t f[40] = {};
			uint32_t m = n < 40 ? n : 40;
			if (n < 16 || pl_read(f, m, &got) || got < 16)
				return false;
			int tag = f[0] | f[1] << 8;
			if (tag == 0xfffe && got >= 26)
				tag = f[24] | f[25] << 8;
			w.ch = f[2] | f[3] << 8, w.rate = le32(f + 4), w.bits = f[14] | f[15] << 8, w.flt = tag == 3;
			if (tag != 1 && tag != 3)
				return false;
		} else if (!memcmp(h, "data", 4)) {
			w.data = pos + 8;
			if (n > size - w.data)
				n = size - w.data;
			int fr = w.ch * w.bits / 8;
			if (w.ch < 1 || w.ch > 2 || fr < 1 || w.rate < 8000 || w.rate > 96000 || (w.flt ? w.bits != 32 : (w.bits != 16 && w.bits != 24 && w.bits != 32 && w.bits != 8)))
				return false;
			w.frames = n / (uint32_t) fr;
			return w.frames > 0 && !pl_seek(w.data);
		}
		if (n > size)
			return false;
		pos += 8 + n + (n & 1);
	}
	return false;
}
int wavRead(const Wav& w, int16_t* out, int n, int ch) {
	static uint8_t b[4096];
	int bs = w.bits / 8, fr = bs * w.ch, done = 0;
	while (done < n) {
		uint32_t want = (uint32_t) (n - done) * (uint32_t) fr, got = 0;
		uint32_t cap = sizeof b / (uint32_t) fr * (uint32_t) fr;
		if (want > cap)
			want = cap;
		if (pl_read(b, want, &got) || got < (uint32_t) fr)
			break;
		int m = (int) (got / (uint32_t) fr);
		const uint8_t* p = b;
		for (int i = 0; i < m; i++) {
			int32_t s[2];
			for (int c = 0; c < w.ch; c++, p += bs) {
				if (w.flt) {
					float x;
					memcpy(&x, p, 4);
					s[c] = (int32_t) (clampf(x, -1.f, 1.f) * 32767.f);
				} else if (bs == 2)
					s[c] = (int16_t) (p[0] | p[1] << 8);
				else if (bs == 3)
					s[c] = (int16_t) (p[1] | p[2] << 8);
				else if (bs == 4)
					s[c] = (int16_t) (p[2] | p[3] << 8);
				else
					s[c] = ((int) p[0] - 128) * 256;
			}
			if (ch == 2)
				out[0] = (int16_t) s[0], out[1] = (int16_t) s[w.ch - 1], out += 2;
			else
				*out++ = (int16_t) (w.ch == 2 ? (s[0] + s[1]) / 2 : s[0]);
		}
		done += m;
		if (got < want)
			break;
	}
	return done;
}

// ------------------------------------------------------------------------------------------------ tempo
Tempo tempoOfLoop(uint32_t frames, float rate, const char* name) {
	Tempo t;
	t.len = frames;
	float sec = (float) frames / rate, said = 0.f;
	for (const char* p = name; *p; p++) // a number from 60 to 200 in the name is its tempo
		if (isdigit((unsigned char) *p) && (p == name || !isdigit((unsigned char) p[-1]))) {
			int v = 0, k = 0;
			while (isdigit((unsigned char) p[k]))
				v = v * 10 + p[k++] - '0';
			if (k >= 2 && k <= 3 && v >= 60 && v <= 200)
				said = (float) v;
		}
	float best = 1e9f;
	for (int b = 1; b <= 8; b *= 2) {
		float bpm = 240.f * (float) b / sec, e = said > 0.f ? std::fabs(std::log2(bpm / said)) : std::fabs(std::log2(bpm / 105.f));
		if (e < best)
			best = e, t.bars = b, t.bpm = bpm;
	}
	if (said > 0.f && best > 0.03f && said * sec / 240.f > 0.9f) { // not cut to whole bars: its tempo is right, the tail goes
		int b = 1;
		while (b < 8 && (float) (b * 2) * 240.f / said <= sec * 1.02f)
			b *= 2;
		uint32_t n = (uint32_t) ((float) b * 240.f / said * rate);
		if (n <= frames)
			t.bars = b, t.bpm = said, t.len = n;
	}
	return t;
}
Tempo tempoOfSong(const int16_t* d, uint32_t frames, int ch, float rate, int bars, float* o) {
	Tempo t;
	t.bars = bars;
	static const int HOP = 128;
	int n = (int) (frames / HOP);
	if (n > 5900)
		n = 5900;
	if (n < 600)
		return t;
	// onset strength: how much louder each 3 ms is than before, lows and highs apart
	float lp = 0.f, pl = 1.f, ph = 1.f;
	for (int i = 0; i < n; i++) {
		float a = 1.f, b = 1.f;
		const int16_t* p = d + (size_t) i * HOP * (size_t) ch;
		for (int k = 0; k < HOP; k += 2) {
			float x = (float) p[k * ch] * (1.f / 256.f);
			lp += (x - lp) * 0.04f;
			a += lp * lp, b += (x - lp) * (x - lp);
		}
		float la = std::log2(a), lb = std::log2(b);
		o[i] = clampf(la - pl, 0.f, 6.f) * (la > 8.f ? 1.f : 0.2f) + 0.7f * clampf(lb - ph, 0.f, 6.f) * (lb > 8.f ? 1.f : 0.2f);
		pl += (la - pl) * 0.4f, ph += (lb - ph) * 0.4f;
	}
	float mean = 0.f;
	for (int i = 0; i < n; i++)
		mean += o[i];
	mean /= (float) n;
	for (int i = 0; i < n; i++)
		o[i] -= mean;
	float hps = rate / HOP;
	// the search itself: on a smoothed quarter of it (12 ms), so that no narrow peak slips through
	float* c = o + n;
	int nc = n / 4;
	for (int i = 0; i < nc; i++) {
		float x = 0.f;
		static const float T[8] = {1.f, 2.f, 3.f, 4.f, 4.f, 3.f, 2.f, 1.f};
		for (int k = 0; k < 8; k++) {
			int j = i * 4 + k - 2;
			x += j >= 0 && j < n ? T[k] * o[j] : 0.f;
		}
		c[i] = x * 0.05f;
	}
	auto corr = [](const float* o, int n, float lag) { // the autocorrelation at a fractional lag
		int l = (int) lag;
		float f = lag - (float) l, s = 0.f;
		int m = n - l - 1;
		if (m < n / 12)
			return 0.f;
		for (int i = 0; i < m; i++)
			s += o[i] * (o[i + l] + (o[i + l + 1] - o[i + l]) * f);
		float q = (float) m / (0.4f * (float) n);
		return s / (float) m * (q < 1.f ? q : 1.f);
	};
	auto ac = [&](float lag) { return corr(o, n, lag); };
	float best = 0.f, bpm = 0.f;
	for (float b = 66.f; b < 180.f; b *= 1.004f) {
		float beat = 15.f / b * hps, w = std::log2(b / 110.f);
		float a = corr(c, nc, beat), a2 = corr(c, nc, 2.f * beat), a4 = corr(c, nc, 4.f * beat), a8 = corr(c, nc, 8.f * beat), lo = a < a2 ? a : a2;
		if (a4 < lo)
			lo = a4;
		float s = (1.5f * a + 1.f * a2 + 1.f * a4 + 1.f * a8 + 0.5f * lo + 0.3f * corr(c, nc, 0.25f * beat)) * std::exp(-0.4f * w * w);
		if (s > best)
			best = s, bpm = b;
	}
	if (bpm <= 0.f)
		return t;
	for (int round = 0; round < 2; round++) { // finer, on the longest lag that fits
		float st = round ? 0.0003f : 0.0015f, c = bpm, top = -1e9f;
		int mul = (int) ((float) n * 0.55f / (60.f / c * hps));
		mul = mul >= 8 ? 8 : mul >= 4 ? 4 : 2;
		for (int k = -6; k <= 6; k++) {
			float b = c * (1.f + st * (float) k), s = ac((float) mul * 60.f / b * hps) + 0.6f * ac((float) (mul / 2) * 60.f / b * hps);
			if (s > top)
				top = s, bpm = b;
		}
	}
	float beat = 60.f / bpm * hps;
	// where the beats are, then which of four is the one
	float top = -1e9f, phase = 0.f;
	for (float p = 0.f; p < beat; p += 1.f) {
		float s = 0.f;
		for (float x = p; x < (float) n - 1.f; x += beat)
			s += o[(int) x] + 0.5f * o[(int) x + 1];
		if (s > top)
			top = s, phase = p;
	}
	uint32_t len = (uint32_t) ((float) bars * 4.f * beat * HOP);
	// the one, out of eight half beats: lows on 1 (and 3), the snare's highs on 2 and 4, and what begins there
	static float ev_[2][48][3];
	float tl = 1.f, th = 1.f, to = 0.01f;
	int nb[2] = {};
	for (int h = 0; h < 2; h++)
		for (float x = phase + 0.5f * (float) h * beat; x < (float) n - 24.f && nb[h] < 48; x += beat, nb[h]++) {
			const int16_t* p = d + (size_t) ((int) x * HOP) * (size_t) ch;
			float l = 0.f, el = 0.f, eh = 0.f;
			for (int k = 0; k < 2400; k += 2) {
				float y = (float) p[k * ch] * (1.f / 256.f);
				l += (y - l) * 0.03f;
				el += l * l, eh += (y - l) * (y - l);
			}
			float* e = ev_[h][nb[h]];
			e[0] = std::sqrt(el), e[1] = std::sqrt(eh), e[2] = o[(int) x] + o[(int) x + 1];
			tl += e[0], th += e[1], to += std::fabs(e[2]);
		}
	static const float WL[4] = {1.5f, -0.5f, 0.5f, -0.5f}, WH_[4] = {-0.6f, 0.6f, -0.6f, 0.6f}, WO[4] = {0.8f, 0.3f, 0.5f, 0.3f};
	float one = -1e9f, at = phase;
	for (int k = 0; k < 8; k++) {
		int h = k & 1;
		float s = h ? -0.2f : 0.f, p = phase + 0.5f * (float) k * beat;
		for (int i = 0; i < nb[h]; i++) {
			const float* e = ev_[h][i];
			int q = (i - k / 2) & 3;
			s += 1.5f * WL[q] * e[0] / tl + WH_[q] * e[1] / th + WO[q] * e[2] / to;
		}
		if ((uint32_t) (p * HOP) + len < frames && s > one)
			one = s, at = p;
	}
	t.bpm = bpm, t.len = len, t.start = (uint32_t) (at * HOP);
	if (t.start > 200)
		t.start -= 200; // a little before the attack
	if (t.start + t.len > frames)
		t.start = 0, t.len = t.len < frames ? t.len : frames;
	return t;
}
int keyOf(const int16_t* d, uint32_t frames, int ch, float rate) {
	// Goertzel on 48 notes, every fourth frame
	float sr = rate * 0.25f, ch12[12] = {}, total = 0.f;
	int n = (int) (frames / 4);
	if (n > 60000)
		n = 60000;
	if (n < 8000)
		return -1;
	for (int note = 45; note < 81; note++) {
		float w = 2.f * gfm::PI * 440.f * std::exp2((float) (note - 69) / 12.f) / sr, c = 2.f * std::cos(w);
		float e = 0.f;
		for (int seg = 0; seg + 4000 <= n; seg += 8000) {
			float a = 0.f, b = 0.f;
			for (int i = 0; i < 4000; i++) {
				const int16_t* p = d + (size_t) (seg + i) * 4 * (size_t) ch;
				float x = (float) (p[0] + p[ch]) * (1.f / 65536.f) + c * a - b;
				b = a, a = x;
			}
			e += std::sqrt(clampf(a * a + b * b - c * a * b, 0.f, 1e12f));
		}
		ch12[note % 12] += e, total += e;
	}
	if (total < 1.f)
		return -1;
	static const float MA[12] = {6.35f, 2.23f, 3.48f, 2.33f, 4.38f, 4.09f, 2.52f, 5.19f, 2.39f, 3.66f, 2.29f, 2.88f};
	static const float MI[12] = {6.33f, 2.68f, 3.52f, 5.38f, 2.60f, 3.53f, 2.54f, 4.75f, 3.98f, 2.69f, 3.34f, 3.17f};
	float best = -1e9f;
	int key = -1;
	for (int k = 0; k < 24; k++) {
		const float* P = k < 12 ? MI : MA;
		float s = 0.f;
		for (int i = 0; i < 12; i++)
			s += ch12[(i + k) % 12] / total * (P[i] - (k < 12 ? 3.709f : 3.4825f));
		if (s > best)
			best = s, key = k;
	}
	return key; // 0..11 minor, 12..23 major (as App::setKey)
}
void kindsOf(const Loop& l, uint8_t kinds[64]) {
	int steps = l.bars * 16;
	memset(kinds, 0, 64);
	if (!l.d || steps < 1)
		return;
	float lo[64] = {}, hi[64] = {}, al[64] = {}, mean = 0.f;
	int m = steps < 64 ? steps : 64;
	float per = (float) l.n / (float) steps;
	for (int s = 0; s < m; s++) {
		float a = 0.f, b = 0.f;
		int from = (int) ((float) l.start + per * (float) s), n = (int) (per * 0.6f);
		if (n > 4000)
			n = 4000;
		for (int i = 0; i < n; i++) {
			float x = (float) l.d[(size_t) (from + i) * l.ch] * (1.f / 32768.f);
			a += (x - a) * 0.025f, b += (x - b) * 0.45f;
			lo[s] += a * a, hi[s] += (x - b) * (x - b), al[s] += x * x;
		}
		mean += al[s];
	}
	mean /= (float) m;
	for (int s = 0; s < m; s++) {
		float before = al[(s + m - 1) % m];
		if (al[s] < 0.12f * mean)
			continue;
		if (lo[s] > 0.45f * al[s] && al[s] > 0.5f * mean)
			kinds[s] = 1;
		else if (al[s] > 0.75f * mean && al[s] > 1.15f * before && lo[s] < 0.4f * al[s])
			kinds[s] = 2;
		else if (hi[s] > 0.02f * al[s])
			kinds[s] = 4;
	}
}
} // namespace gp
