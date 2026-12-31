// SPDX-License-Identifier: GPL-3.0-only
#include "MosaikDsp.hpp"
#include <algorithm>
#include <complex>
#include <cstring>

namespace mosaik {

static const float PI = 3.14159265358979f;

static float median(std::vector<float> v) {
	if (v.empty())
		return 0.f;
	std::nth_element(v.begin(), v.begin() + v.size() / 2, v.end());
	return v[v.size() / 2];
}

/** In place, n a power of two; tw: kept by the caller. */
static void fft(std::vector<std::complex<float>>& x, std::vector<std::complex<float>>& tw) {
	const size_t n = x.size();
	for (size_t i = 1, j = 0; i < n; i++) {
		size_t bit = n >> 1;
		for (; j & bit; bit >>= 1)
			j ^= bit;
		j ^= bit;
		if (i < j)
			std::swap(x[i], x[j]);
	}
	if (tw.size() != n / 2) {
		tw.resize(n / 2);
		for (size_t i = 0; i < n / 2; i++)
			tw[i] = std::polar(1.f, -2.f * PI * (float) i / (float) n);
	}
	for (size_t len = 2; len <= n; len <<= 1) {
		size_t half = len / 2, st = n / len;
		for (size_t i = 0; i < n; i += len)
			for (size_t k = 0; k < half; k++) {
				std::complex<float> w = tw[k * st], b = x[i + k + half], a = x[i + k];
				std::complex<float> t(w.real() * b.real() - w.imag() * b.imag(), w.real() * b.imag() + w.imag() * b.real());
				x[i + k] = a + t;
				x[i + k + half] = a - t;
			}
	}
}

void append(Audio& to, const Audio& from) {
	if (from.L.empty())
		return;
	if (to.L.empty()) {
		to = from;
		return;
	}
	double st = from.sr / to.sr;
	size_t n = (size_t) (from.frames() / st), at = to.frames();
	to.L.resize(at + n);
	to.R.resize(at + n);
	for (size_t i = 0; i < n; i++) {
		double p = i * st;
		size_t j = std::min((size_t) p, from.frames() - 1), k = std::min(j + 1, from.frames() - 1);
		float f = (float) (p - (double) j);
		to.L[at + i] = from.L[j] + (from.L[k] - from.L[j]) * f;
		to.R[at + i] = from.R[j] + (from.R[k] - from.R[j]) * f;
	}
}

// ------------------------------------------------------------------------------------------------ analysis
std::shared_ptr<Analysis> analyse(std::shared_ptr<const Audio> audio, const std::vector<int64_t>& joints,
                                  const std::atomic<bool>* cancel, std::atomic<float>* progress) {
	std::shared_ptr<Analysis> an = std::make_shared<Analysis>();
	an->audio = audio;
	an->joints = joints;
	const Audio& a = *audio;
	const int64_t n = (int64_t) a.frames();
	// mono at about 22 kHz (a windowed sinc before leaving samples out)
	const int dec = std::max(1, (int) std::lround(a.sr / 22050.f));
	an->lowRate = a.sr / dec;
	std::vector<float>& x = an->low;
	x.resize(n / dec);
	{
		const int H = dec == 1 ? 0 : 8 * dec;
		std::vector<float> h(2 * H + 1);
		float sum = 0;
		for (int i = -H; i <= H; i++) {
			float t = i / (float) dec, s = i == 0 ? 1.f : std::sin(PI * 0.9f * t) / (PI * 0.9f * t);
			h[i + H] = s * (0.5f + 0.5f * std::cos(PI * i / (H + 1.f)));
			sum += h[i + H];
		}
		for (float& c : h)
			c /= sum;
		for (size_t i = 0; i < x.size(); i++) {
			float s = 0;
			int64_t c = (int64_t) i * dec;
			for (int k = -H; k <= H; k++) {
				int64_t p = c + k;
				if (p >= 0 && p < n)
					s += h[k + H] * (a.L[p] + a.R[p]);
			}
			x[i] = 0.5f * s;
		}
	}
	const double sr = an->lowRate;
	const int hop = std::max(1, (int) std::lround(sr * 0.01));
	an->hop = (double) hop * dec;
	const int m = (int) x.size();
	const int frames = std::max(1, m / hop);
	an->midi.assign(frames, -1.f);
	an->ap.assign(frames, 1.f);
	an->rms.assign(frames, 0.f);
	an->flux.assign(frames, 0.f);

	for (int f = 0; f < frames; f++) {
		int c = f * hop, e = std::min(m, c + hop * 2);
		double s = 0;
		for (int i = c; i < e; i++)
			s += x[i] * x[i];
		an->rms[f] = e > c ? (float) std::sqrt(s / (e - c)) : 0.f;
		an->peakRms = std::max(an->peakRms, an->rms[f]);
	}

	// how new a frame sounds: rising log magnitudes
	{
		const int N = 1024;
		std::vector<std::complex<float>> z(N), tw;
		std::vector<float> win(N), last(N / 2, 0.f);
		for (int i = 0; i < N; i++)
			win[i] = 0.5f - 0.5f * std::cos(2 * PI * i / N);
		for (int f = 0; f < frames; f++) {
			if (cancel && (f & 63) == 0 && cancel->load())
				return nullptr;
			int c = f * hop - N / 2 + hop;
			for (int i = 0; i < N; i++) {
				int p = c + i;
				z[i] = p >= 0 && p < m ? x[p] * win[i] : 0.f;
			}
			fft(z, tw);
			float s = 0;
			for (int k = 2; k < N / 2; k++) {
				float g = std::log1p(100.f * std::abs(z[k]) / N * 4.f / std::max(1e-4f, an->peakRms * 0.5f) * 0.1f);
				s += std::max(0.f, g - last[k]);
				last[k] = g;
			}
			an->flux[f] = f ? s / (N / 2) : 0.f;
			if (progress)
				progress->store(0.2f * f / frames);
		}
	}

	// the pitch (YIN)
	const int tMin = std::max(2, (int) (sr / 1500.0)), tMax = (int) (sr / 50.0), W = 512;
	std::vector<float> d(tMax + 2), cm(tMax + 2);
	const float quiet = std::max(1e-5f, an->peakRms * 0.02f);
	for (int f = 0; f < frames; f++) {
		if (cancel && (f & 31) == 0 && cancel->load())
			return nullptr;
		if (progress)
			progress->store(0.2f + 0.7f * f / frames);
		int c = f * hop;
		if (an->rms[f] < quiet || c + W + tMax + 2 >= m)
			continue;
		const float* p = &x[c];
		for (int t = 1; t <= tMax + 1; t++) {
			float s = 0;
			const float* q = p + t;
			for (int i = 0; i < W; i++) {
				float u = p[i] - q[i];
				s += u * u;
			}
			d[t] = s;
		}
		float run = 0;
		cm[0] = 1.f;
		for (int t = 1; t <= tMax + 1; t++) {
			run += d[t];
			cm[t] = run > 1e-12f ? d[t] * t / run : 1.f;
		}
		int best = -1;
		for (int t = tMin; t <= tMax; t++)
			if (cm[t] < 0.15f) {
				while (t < tMax && cm[t + 1] < cm[t])
					t++;
				best = t;
				break;
			}
		if (best < 0) {
			best = tMin;
			for (int t = tMin; t <= tMax; t++)
				if (cm[t] < cm[best])
					best = t;
		}
		float y0 = cm[best - 1], y1 = cm[best], y2 = cm[best + 1], den = y0 - 2 * y1 + y2;
		float t = best + (std::fabs(den) > 1e-9f ? std::max(-0.5f, std::min(0.5f, 0.5f * (y0 - y2) / den)) : 0.f);
		an->ap[f] = std::max(0.f, std::min(1.f, y1));
		if (an->ap[f] < 0.35f)
			an->midi[f] = 69.f + 12.f * std::log2((float) sr / t / 440.f);
	}
	return an;
}

/** The strongest note in something with several (spectrum, harmonics added up). Returns how much it stands out 0..1. */
static float strongest(const Analysis& an, int64_t a, int64_t b, float& pitch) {
	const int N = 8192;
	int dec = (int) std::lround(an.audio->sr / an.lowRate);
	int64_t la = a / dec, lb = std::min<int64_t>(b / dec, (int64_t) an.low.size());
	// without the attack: a drum on the first beat says nothing about the note
	la += std::min<int64_t>((lb - la) / 4, (int64_t) (0.03 * an.lowRate));
	int len = (int) std::min<int64_t>(lb - la, N);
	if (len < 512)
		return 0.f;
	std::vector<std::complex<float>> z, tw;
	z.assign(N, 0.f);
	for (int i = 0; i < len; i++)
		z[i] = an.low[la + i] * (0.5f - 0.5f * std::cos(2 * PI * i / len));
	fft(z, tw);
	std::vector<float> mag;
	mag.resize(N / 2);
	double tot = 0;
	for (int k = 0; k < N / 2; k++)
		mag[k] = std::sqrt(std::abs(z[k])), tot += mag[k];
	double mean = tot / (N / 2);
	if (mean < 1e-9)
		return 0.f;
	float s[128] = {}, at[128] = {}, sum = 0;
	int bestN = -1;
	const int LO = 40, HI = 88;
	for (int nt = LO; nt <= HI; nt++) {
		for (int h = 1; h <= 5; h++) {
			float f = 440.f * std::pow(2.f, (nt - 69) / 12.f) * h;
			int k0 = (int) (f * std::pow(2.f, -0.45f / 12) / an.lowRate * N), k1 = (int) std::ceil(f * std::pow(2.f, 0.45f / 12) / an.lowRate * N);
			float pk = 0;
			int pkAt = k0;
			for (int k = std::max(1, k0); k <= k1 && k < N / 2; k++)
				if (mag[k] > pk)
					pk = mag[k], pkAt = k;
			s[nt] += pk * std::pow(0.75f, h - 1.f);
			if (h == 1)
				at[nt] = (float) pkAt;
		}
		sum += s[nt];
		if (bestN < 0 || s[nt] > s[bestN])
			bestN = nt;
	}
	float avg = sum / (HI - LO + 1), out = s[bestN] > 0 ? 1.f - avg / s[bestN] : 0.f;
	float m = 69.f + 12.f * std::log2(std::max(1.f, at[bestN]) / N * (float) an.lowRate / 440.f);
	pitch = std::fabs(m - bestN) < 0.6f && bestN > 52 ? m : (float) bestN; // (low notes: the bins are too wide)
	return out;
}

// ------------------------------------------------------------------------------------------------ slices
static void findLoop(const Audio& a, Slice& s) {
	const int64_t len = s.b - s.a;
	const double T = s.pitch > 0 ? a.sr / (440.0 * std::pow(2.0, (s.pitch - 69) / 12.0)) : a.sr / 200.0;
	const int64_t la = s.a + len * 3 / 10, end = s.b - std::max<int64_t>(len / 10, 64);
	int64_t want = end - la;
	int W = (int) std::max(128.0, std::min(1024.0, 2 * T));
	want = std::max<int64_t>((int64_t) T, want);
	int64_t bestL = want;
	double bestC = -2;
	int stepL = std::max(1, (int) (T / 64)), stepI = std::max(1, W / 128);
	for (int64_t L = std::max<int64_t>((int64_t) std::ceil(T), want - (int64_t) (2 * T)); L <= want; L += stepL) {
		if (la + L + W >= (int64_t) a.frames())
			break;
		double xy = 0, xx = 1e-12, yy = 1e-12;
		for (int i = -W / 2; i < W / 2; i += stepI) {
			int64_t p = la + i;
			if (p < 0)
				continue;
			float u = a.L[p] + a.R[p], v = a.L[p + L] + a.R[p + L];
			xy += u * v, xx += u * u, yy += v * v;
		}
		double c = xy / std::sqrt(xx * yy);
		if (c > bestC)
			bestC = c, bestL = L;
	}
	s.la = la;
	s.lb = std::min<int64_t>(la + bestL, (int64_t) a.frames() - 2);
	s.xf = (int) std::max<int64_t>(16, std::min<int64_t>((int64_t) (0.05 * a.sr), std::min((s.lb - s.la) * 6 / 10, s.la - s.a)));
	s.alike = bestC > 0.6;
}

std::shared_ptr<Keys> cut(std::shared_ptr<const Analysis> anp, float fine, const std::atomic<bool>* cancel) {
	const Analysis& an = *anp;
	const Audio& au = *an.audio;
	std::shared_ptr<Keys> K = std::make_shared<Keys>();
	K->an = anp;
	const int F = (int) an.rms.size();
	fine = std::max(0.f, std::min(1.f, fine));
	const float gate = std::max(1e-5f, an.peakRms * 0.03f);
	const int minGap = (int) std::lround(28 - 22 * fine);              // 280 … 60 ms
	const int maxLen = (int) std::lround(200 * std::pow(0.09f, fine)); // 2 s … 180 ms
	const float sens = 3.2f - 1.9f * fine;

	// the pitch without single wrong frames, then in whole notes that stay a while
	std::vector<int> note(F, -1);
	for (int f = 0; f < F; f++) {
		std::vector<float> w;
		for (int i = std::max(0, f - 2); i <= std::min(F - 1, f + 2); i++)
			if (an.midi[i] > 0)
				w.push_back(an.midi[i]);
		if (w.size() >= 3) {
			float m = median(w);
			int prev = f ? note[f - 1] : -1;
			note[f] = prev >= 0 && std::fabs(m - prev) < 0.7f ? prev : (int) std::lround(m); // (vibrato stays)
		}
	}

	std::vector<char> cutAt(F + 1, 0);
	{ // new sounds
		int last = -1000;
		for (int f = 1; f < F; f++) {
			float mean = 0;
			int n = 0;
			for (int i = std::max(0, f - 12); i < std::min(F, f + 13); i++)
				mean += an.flux[i], n++;
			mean /= std::max(1, n);
			bool peak = an.flux[f] >= an.flux[f - 1] && (f + 1 >= F || an.flux[f] > an.flux[f + 1]);
			if (peak && an.flux[f] > mean * sens * 0.6f + 0.012f && f - last >= minGap && an.rms[std::min(F - 1, f + 2)] > gate)
				cutAt[f] = 1, last = f;
		}
		// another note sung or played without a new attack
		int cur = -1, cand = -1, since = 0;
		for (int f = 0; f < F; f++) {
			if (note[f] < 0)
				continue;
			if (note[f] == cur) {
				cand = -1;
				continue;
			}
			if (note[f] != cand)
				cand = note[f], since = f;
			if (f - since >= (int) std::lround(9 - 6 * fine)) {
				bool near = false;
				for (int i = std::max(0, since - 5); i <= std::min(F - 1, since + 5); i++)
					near = near || cutAt[i];
				if (cur >= 0 && !near)
					cutAt[since] = 1;
				cur = cand, cand = -1;
			}
		}
	}
	for (int64_t j : an.joints)
		cutAt[std::max(0, std::min(F, (int) std::ceil(j / an.hop)))] = 1;

	// from cut to cut, silence left out, long ones divided
	const int MINLEN = 6;
	auto emit = [&](int a, int b) {
		if (b - a < MINLEN)
			return;
		int parts = (int) std::ceil((b - a) / (float) maxLen);
		for (int p = 0; p < parts; p++) {
			Slice s;
			int fa = a + (b - a) * p / parts, fb = a + (b - a) * (p + 1) / parts;
			s.a = std::max<int64_t>(0, (int64_t) (fa * an.hop));
			s.b = std::min<int64_t>((int64_t) au.frames(), (int64_t) (fb * an.hop));
			if (s.b - s.a > (int64_t) (0.04 * au.sr))
				K->slices.push_back(s);
		}
	};
	int from = -1, still = 0;
	for (int f = 0; f <= F; f++) {
		bool loud = f < F && an.rms[f] > gate;
		if (f == F || (cutAt[f] && from >= 0)) {
			if (from >= 0)
				emit(from, f);
			from = -1, still = 0;
			if (f == F)
				break;
		}
		if (loud) {
			if (from < 0)
				from = f;
			still = 0;
		}
		else if (from >= 0 && ++still >= 4) {
			emit(from, f - 3);
			from = -1, still = 0;
		}
	}

	// a cut exactly before the attack: up to 12 ms back or forth to where it is quietest
	for (Slice& s : K->slices) {
		int64_t w = (int64_t) (0.012 * au.sr), h = std::max<int64_t>(8, (int64_t) (0.001 * au.sr)), at = s.a;
		float best = 1e30f;
		for (int64_t p = std::max<int64_t>(0, s.a - w); p + h < s.b && p <= s.a + w / 2; p += h) {
			float e = 0;
			for (int64_t i = p; i < p + h; i++)
				e += std::fabs(au.L[i]) + std::fabs(au.R[i]);
			if (e < best)
				best = e, at = p;
		}
		s.a = at;
	}

	// the note of each slice
	std::vector<float> stand(K->slices.size(), 0.f), poly(K->slices.size(), -1.f);
	int clear = 0;
	for (size_t i = 0; i < K->slices.size(); i++) {
		if (cancel && (i & 15) == 0 && cancel->load())
			return nullptr;
		Slice& s = K->slices[i];
		int fa = (int) (s.a / an.hop), fb = std::min(F, std::max(fa + 1, (int) (s.b / an.hop)));
		std::vector<float> p;
		float ap = 0, rm = 0;
		for (int f = fa; f < fb; f++) {
			rm = std::max(rm, an.rms[f]);
			if (an.midi[f] > 0)
				p.push_back(an.midi[f]), ap += an.ap[f];
		}
		s.gain = std::max(0.35f, std::min(6.f, 0.2f / std::max(1e-4f, rm)));
		float voiced = p.size() / (float) (fb - fa);
		if (!p.empty() && voiced > 0.35f) {
			ap /= p.size();
			float m = median(p), dev = 0;
			for (float v : p)
				dev += std::min(2.f, std::fabs(v - m));
			dev /= p.size();
			float len = std::min(1.f, (fb - fa) / 25.f);
			float q = voiced * (1.f - ap) / (1.f + 1.5f * dev) * (0.5f + 0.5f * len);
			if (q > 0.3f && m > 23.5f && m < 107.5f) {
				s.pitch = m, s.q = q;
				clear++;
				continue;
			}
		}
		stand[i] = strongest(an, s.a, s.b, poly[i]);
	}
	// chords and full mixes have no single clear note: their strongest one, but always behind the clear ones
	bool few = clear < 6 || clear < (int) K->slices.size() / 3;
	for (size_t i = 0; i < K->slices.size(); i++) {
		Slice& s = K->slices[i];
		if (s.pitch < 0 && poly[i] > 0 && stand[i] > (few ? 0.42f : 0.5f))
			s.pitch = poly[i], s.q = 0.3f * stand[i];
	}

	float weight[12] = {};
	for (size_t i = 0; i < K->slices.size(); i++) {
		Slice& s = K->slices[i];
		if (cancel && (i & 15) == 0 && cancel->load())
			return nullptr;
		if (s.pitch < 0)
			continue;
		s.note = std::max(0, std::min(127, (int) std::lround(s.pitch)));
		findLoop(au, s);
		s.held = s.pitch;
		float sum = 0;
		int cnt = 0;
		for (int f = (int) std::ceil(s.la / an.hop); f < F && f < (int) (s.lb / an.hop); f++)
			if (std::fabs(an.midi[f] - s.pitch) < 1.f)
				sum += an.midi[f], cnt++;
		if (cnt >= 3)
			s.held = sum / cnt;
		K->key[s.note].push_back((int) i);
		weight[s.note % 12] += s.q * (float) (s.b - s.a);
		K->used++;
	}
	bool any = false;
	for (int n = 0; n < 128; n++) {
		if (K->key[n].empty())
			continue;
		std::stable_sort(K->key[n].begin(), K->key[n].end(), [&](int a, int b) { return K->slices[a].q > K->slices[b].q; });
		K->keysUsed++;
		if (!any)
			K->lo = n;
		K->hi = n, any = true;
	}
	if (K->keysUsed >= 4) { // Krumhansl's profiles
		static const float MAJ[12] = {6.35f, 2.23f, 3.48f, 2.33f, 4.38f, 4.09f, 2.52f, 5.19f, 2.39f, 3.66f, 2.29f, 2.88f};
		static const float MIN[12] = {6.33f, 2.68f, 3.52f, 5.38f, 2.60f, 3.53f, 2.54f, 4.75f, 3.98f, 2.69f, 3.34f, 3.17f};
		float best = -1e9f, wm = 0;
		for (float w : weight)
			wm += w / 12;
		for (int t = 0; t < 24; t++) {
			const float* P = t < 12 ? MAJ : MIN;
			float pm = 0, xy = 0, yy = 0;
			for (int i = 0; i < 12; i++)
				pm += P[i] / 12;
			for (int i = 0; i < 12; i++) {
				float y = P[i] - pm;
				xy += (weight[(i + t) % 12] - wm) * y, yy += y * y;
			}
			float c = xy / std::sqrt(yy);
			if (c > best)
				best = c, K->tonic = t;
		}
	}

	// the picture
	size_t si = 0;
	float top = 1e-6f;
	for (int c = 0; c < COLUMNS; c++) {
		int64_t a = (int64_t) au.frames() * c / COLUMNS, b = std::max(a + 1, (int64_t) au.frames() * (c + 1) / COLUMNS), mid = (a + b) / 2;
		float pk = 0;
		for (int64_t i = a; i < b && i < (int64_t) au.frames(); i++)
			pk = std::max(pk, std::max(std::fabs(au.L[i]), std::fabs(au.R[i])));
		K->colPeak[c] = pk;
		top = std::max(top, pk);
		while (si + 1 < K->slices.size() && K->slices[si].b <= mid)
			si++;
		K->colSlice[c] = !K->slices.empty() && mid >= K->slices[si].a && mid < K->slices[si].b ? (int) si : -1;
	}
	for (float& p : K->colPeak)
		p /= top;
	return K;
}

const char* noteName(int n) {
	static const char* const N[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
	return N[((n % 12) + 12) % 12];
}
std::string keyName(int t) { return t < 0 ? "" : std::string(noteName(t % 12)) + (t < 12 ? " MAJ" : " MIN"); }

// ------------------------------------------------------------------------------------------------ choosing
Choice Picker::pick(const Keys& k, float played, float variety, int reach, int chord) {
	Choice c;
	int n = (int) std::lround(played);
	c.target = played;
	if (!k.used)
		return c;
	auto from = [&](int nt) {
		const std::vector<int>& l = k.key[nt];
		int pool = 1 + (int) std::lround(std::max(0.f, std::min(1.f, variety)) * (l.size() - 1));
		return l[turn[nt]++ % pool];
	};
	auto has = [&](int nt) { return nt >= 0 && nt < 128 && !k.key[nt].empty(); };
	if (has(n)) {
		c.slice = from(n);
		return c;
	}
	for (int d = 1; d <= reach; d++) { // down first: a slice tuned up a little sounds better than one tuned down
		for (int nt : {n - d, n + d})
			if (has(nt)) {
				c.slice = from(nt);
				c.borrowed = true;
				return c;
			}
	}
	// out of reach: a note of the chord that is there, else the same note in another octave, else the nearest one
	int best = -1;
	if (chord)
		for (int d = 1; d < 60 && best < 0; d++)
			for (int nt : {n - d, n + d})
				if (best < 0 && has(nt) && (chord >> (nt % 12) & 1))
					best = nt;
	for (int o = 12; o <= 48 && best < 0; o += 12)
		for (int nt : {n + o, n - o})
			if (best < 0 && has(nt))
				best = nt;
	for (int d = 1; d < 128 && best < 0; d++)
		for (int nt : {n - d, n + d})
			if (best < 0 && has(nt))
				best = nt;
	c.slice = from(best);
	c.target = (float) best;
	c.moved = true;
	return c;
}

// ------------------------------------------------------------------------------------------------ playing
void Player::setKeys(const std::shared_ptr<const Keys>& k) {
	keys = k;
	std::memset(picker.turn, 0, sizeof(picker.turn));
	for (Voice& x : v)
		if (x.stage)
			x.dying = true;
}
void Player::killAll() {
	for (Voice& x : v)
		if (x.stage)
			x.dying = true;
}
void Player::start(int src, int slice, float target, int note, float vel, const Controls& c) {
	// the same source again, or one voice only: the old one goes at once (3 ms)
	int alive = 0;
	Voice* old = nullptr;
	for (Voice& x : v) {
		if (!x.stage || x.dying)
			continue;
		if (!c.poly || (x.src == src && x.gate)) {
			x.dying = true;
			continue;
		}
		alive++;
		// first one already let go, then the oldest
		if (!old || (old->gate && !x.gate) || (old->gate == x.gate && x.age < old->age))
			old = &x;
	}
	if (alive >= VOICES && old)
		old->dying = true;
	Voice* f = nullptr;
	for (Voice& x : v)
		if (!x.stage) {
			f = &x;
			break;
		}
	if (!f) { // many notes within 3 ms
		for (Voice& x : v)
			if (x.dying && (!f || x.age < f->age))
				f = &x;
		if (!f)
			f = &v[0];
	}
	f->k = keys;
	f->slice = slice, f->src = src, f->note = note;
	f->pos = (double) keys->slices[slice].a;
	f->target = target;
	f->stage = 1, f->env = 0.f, f->vel = vel, f->kill = 1.f;
	f->dying = false, f->gate = true, f->hold = c.hold;
	f->age = ++clock;
}
void Player::on(int src, float note, float vel, const Controls& c) {
	if (!keys || !keys->used)
		return;
	Choice ch = picker.pick(*keys, note + 12.f * c.octave, c.variety, c.reach, c.chord);
	if (ch.slice >= 0)
		start(src, ch.slice, ch.target, (int) std::lround(ch.target), vel, c);
}
void Player::onSlice(int src, int slice, float vel, const Controls& c) {
	if (!keys || slice < 0 || slice >= (int) keys->slices.size() || keys->slices[slice].pitch < 0)
		return;
	const Slice& s = keys->slices[slice];
	start(src, slice, s.pitch, s.note, vel, c);
}
void Player::off(int src) {
	for (Voice& x : v)
		if (x.src == src && x.gate) {
			x.gate = false;
			if (x.stage && x.hold)
				x.stage = 3; // SHOT runs to its end
		}
}
void Player::read(const Audio& a, double pos, float& l, float& r) {
	int64_t i = (int64_t) pos, n = (int64_t) a.frames();
	if (i < 1 || i + 2 >= n) {
		l = r = 0.f;
		return;
	}
	float t = (float) (pos - (double) i);
	auto h = [t](const float* p) { // Hermite
		float c1 = 0.5f * (p[1] - p[-1]), c2 = p[-1] - 2.5f * p[0] + 2.f * p[1] - 0.5f * p[2], c3 = 0.5f * (p[2] - p[-1]) + 1.5f * (p[0] - p[1]);
		return ((c3 * t + c2) * t + c1) * t + p[0];
	};
	l = h(&a.L[i]), r = h(&a.R[i]);
}
void Player::process(const Controls& c, float& outL, float& outR) {
	outL = outR = 0.f;
	auto rateOf = [&](float sec) { return 1.f - std::exp(-1.f / std::max(1.f, sec * rate)); };
	const float killStep = 1.f / (0.003f * rate);
	bool ready = false;
	float kd = 0, kr = 0, ka = 0;
	for (Voice& x : v) {
		if (!x.stage)
			continue;
		if (!ready) {
			ready = true;
			ka = 1.f / std::max(1.f, c.a * rate);
			kd = rateOf(c.d * 0.25f), kr = rateOf(c.r * 0.25f);
		}
		const Keys& K = *x.k;
		const Slice& s = K.slices[x.slice];
		const Audio& a = *K.an->audio;
		// envelope
		if (x.stage == 1) {
			x.env += ka;
			if (x.env >= 1.f)
				x.env = 1.f, x.stage = 2;
		}
		else if (x.stage == 2) {
			float to = x.hold ? c.s : 0.f;
			if (x.hold || !c.noDecay)
				x.env += (to - x.env) * kd;
			if (!x.hold && x.env < 1e-4f)
				x.stage = 0;
		}
		else {
			x.env -= x.env * kr;
			if (x.env < 1e-4f)
				x.stage = 0;
		}
		if (x.dying && (x.kill -= killStep) <= 0.f)
			x.stage = 0;
		if (!x.stage) {
			x.k.reset(); // (never the last one: the module's worker holds every set until nobody plays it)
			x.gate = false;
			continue;
		}
		float l, r;
		read(a, x.pos, l, r);
		float edge = 1.f;
		if (x.hold) {
			double in = x.pos - (double) (s.lb - s.xf);
			if (in > 0) {
				float t = std::min(1.f, (float) (in / s.xf)), l2, r2;
				read(a, x.pos - (double) (s.lb - s.la), l2, r2);
				float g1 = s.alike ? 1.f - t : std::cos(t * PI / 2), g2 = s.alike ? t : std::sin(t * PI / 2);
				l = l * g1 + l2 * g2, r = r * g1 + r2 * g2;
			}
		}
		else
			edge = std::min(1.f, (float) (((double) s.b - x.pos) / (0.006 * a.sr)));
		edge = std::min(edge, (float) ((x.pos - (double) s.a) / (0.0015 * a.sr)));
		float g = x.env * x.vel * x.kill * s.gain * std::max(0.f, edge);
		outL += l * g, outR += r * g;
		x.step = std::exp2((x.target + c.tune - (x.hold ? s.held : s.pitch)) / 12.f) * a.sr / rate;
		x.pos += x.step;
		if (x.hold) {
			if (x.pos >= (double) s.lb)
				x.pos -= (double) (s.lb - s.la);
		}
		else if (x.pos >= (double) s.b) {
			x.stage = 0;
			x.k.reset();
			x.gate = false;
		}
	}
}
int Player::shown(Shown* out, int max) const {
	int n = 0;
	for (const Voice& x : v)
		if (x.stage && !x.dying && n < max && x.k == keys)
			out[n].note = x.note, out[n].slice = x.slice, n++;
	return n;
}
int Player::sounding() const {
	int n = 0;
	for (const Voice& x : v)
		n += x.stage && !x.dying;
	return n;
}
bool Player::idle() const {
	for (const Voice& x : v)
		if (x.stage)
			return false;
	return true;
}

} // namespace mosaik
