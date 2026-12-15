// SPDX-License-Identifier: GPL-3.0-only
// KISTE's sound: see KisteDsp.hpp. Decoders: dr_libs (Public Domain / MIT-0, dep/), stretching: Signalsmith Stretch (MIT).
#include "KisteDsp.hpp"
#include <cstdio>
#include <cstdlib>
#include <numeric>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

#define DR_MP3_IMPLEMENTATION
#define DR_FLAC_IMPLEMENTATION
#define DR_WAV_IMPLEMENTATION
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-variable"
#endif
#include "dr_mp3.h"
#include "dr_flac.h"
#include "dr_wav.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
#include <signalsmith-stretch/signalsmith-stretch.h>

namespace kiste {

// ------------------------------------------------------------------------------------------------ decode
static void fromInterleaved(const float* p, uint64_t frames, unsigned ch, unsigned sr, Audio& out) {
	out.sr = (float) sr;
	out.L.resize(frames);
	if (ch >= 2)
		out.R.resize(frames);
	else
		out.R.clear();
	for (uint64_t i = 0; i < frames; i++) {
		out.L[i] = p[i * ch];
		if (ch >= 2)
			out.R[i] = p[i * ch + 1];
	}
}

static std::string lower(std::string s) {
	for (char& c : s)
		c = (char) std::tolower((unsigned char) c);
	return s;
}

std::FILE* openUtf8(const std::string& path, const char* mode) {
#ifdef _WIN32
	auto wide = [](const std::string& u) {
		int n = MultiByteToWideChar(CP_UTF8, 0, u.c_str(), -1, nullptr, 0);
		std::wstring w(n > 0 ? n : 1, L'\0');
		MultiByteToWideChar(CP_UTF8, 0, u.c_str(), -1, &w[0], n);
		return w;
	};
	return _wfopen(wide(path).c_str(), wide(mode).c_str());
#else
	return std::fopen(path.c_str(), mode);
#endif
}

bool writeWav(const std::string& path, const Audio& a, size_t from, size_t to, int bits) {
	to = std::min(to, a.frames());
	if (to <= from)
		return false;
	FILE* f = openUtf8(path, "wb");
	if (!f)
		return false;
	uint32_t n = (uint32_t) (to - from), sr = (uint32_t) std::lround(a.sr), bps = bits == 32 ? 4 : 3;
	uint32_t bytes = n * 2 * bps;
	auto w32 = [&](uint32_t v) { unsigned char b[4] = {(unsigned char) v, (unsigned char) (v >> 8), (unsigned char) (v >> 16), (unsigned char) (v >> 24)}; std::fwrite(b, 1, 4, f); };
	auto w16 = [&](uint16_t v) { unsigned char b[2] = {(unsigned char) v, (unsigned char) (v >> 8)}; std::fwrite(b, 1, 2, f); };
	std::fwrite("RIFF", 1, 4, f), w32(36 + bytes), std::fwrite("WAVEfmt ", 1, 8, f);
	w32(16), w16(bits == 32 ? 3 : 1), w16(2), w32(sr), w32(sr * 2 * bps), w16((uint16_t) (2 * bps)), w16((uint16_t) bits);
	std::fwrite("data", 1, 4, f), w32(bytes);
	std::vector<unsigned char> buf;
	buf.reserve((size_t) n * 2 * bps);
	for (size_t i = from; i < to; i++)
		for (int c = 0; c < 2; c++) {
			float v = a.at(c, i);
			if (!std::isfinite(v))
				v = 0.f;
			if (bits == 32) {
				uint32_t u;
				std::memcpy(&u, &v, 4);
				for (int k = 0; k < 4; k++)
					buf.push_back((unsigned char) (u >> (8 * k)));
			} else {
				int32_t q = (int32_t) std::lround(std::max(-1.f, std::min(1.f, v)) * 8388607.f);
				for (int k = 0; k < 3; k++)
					buf.push_back((unsigned char) (q >> (8 * k)));
			}
		}
	bool ok = std::fwrite(buf.data(), 1, buf.size(), f) == buf.size();
	return std::fclose(f) == 0 && ok;
}

/** The whole file. */
static bool readFile(const std::string& path, std::vector<uint8_t>& data) {
	FILE* f = openUtf8(path, "rb");
	if (!f)
		return false;
	std::fseek(f, 0, SEEK_END);
	long len = std::ftell(f);
	std::fseek(f, 0, SEEK_SET);
	if (len <= 0 || len > 600L * 1024 * 1024) {
		std::fclose(f);
		return false;
	}
	data.resize((size_t) len);
	size_t got = std::fread(data.data(), 1, data.size(), f);
	std::fclose(f);
	return got == data.size();
}

bool decodeFile(const std::string& path, Audio& out, std::string& err, double maxSeconds) {
	std::vector<uint8_t> data;
	if (!readFile(path, data)) {
		err = "cannot open";
		return false;
	}
	const unsigned char* head = data.data();
	size_t got = data.size();
	std::string ext = lower(path.size() > 5 ? path.substr(path.size() - 5) : path);
	int kind = 0; // 1 mp3, 2 flac, 3 wav
	if (got >= 4 && std::memcmp(head, "fLaC", 4) == 0)
		kind = 2;
	else if (got >= 12 && std::memcmp(head, "RIFF", 4) == 0 && std::memcmp(head + 8, "WAVE", 4) == 0)
		kind = 3;
	else if (got >= 4 && (std::memcmp(head, "RF64", 4) == 0 || std::memcmp(head, "riff", 4) == 0))
		kind = 3;
	else if (got >= 3 && (std::memcmp(head, "ID3", 3) == 0 || (head[0] == 0xFF && (head[1] & 0xE0) == 0xE0)))
		kind = 1;
	else if (ext.find(".mp3") != std::string::npos)
		kind = 1;
	else if (ext.find("flac") != std::string::npos)
		kind = 2;
	else if (ext.find(".wav") != std::string::npos)
		kind = 3;
	unsigned ch = 0, sr = 0;
	uint64_t n = 0;
	float* p = nullptr;
	if (kind == 1) {
		drmp3_config cfg;
		drmp3_uint64 nn = 0;
		p = drmp3_open_memory_and_read_pcm_frames_f32(data.data(), data.size(), &cfg, &nn, nullptr);
		n = nn, ch = cfg.channels, sr = cfg.sampleRate;
	} else if (kind == 2) {
		drflac_uint64 nn = 0;
		p = drflac_open_memory_and_read_pcm_frames_f32(data.data(), data.size(), &ch, &sr, &nn, nullptr);
		n = nn;
	} else if (kind == 3) {
		drwav_uint64 nn = 0;
		p = drwav_open_memory_and_read_pcm_frames_f32(data.data(), data.size(), &ch, &sr, &nn, nullptr);
		n = nn;
	} else {
		err = "not MP3, FLAC or WAV";
		return false;
	}
	auto release = [&]() {
		if (kind == 1)
			drmp3_free(p, nullptr);
		else if (kind == 2)
			drflac_free(p, nullptr);
		else
			drwav_free(p, nullptr);
	};
	if (!p || sr < 8000 || ch < 1) {
		if (p)
			release();
		err = "could not decode";
		return false;
	}
	fromInterleaved(p, std::min<uint64_t>(n, (uint64_t) (maxSeconds * sr)), ch, sr, out);
	release();
	if (out.L.size() < 4096) {
		err = "too short";
		return false;
	}
	return true;
}

// ------------------------------------------------------------------------------------------------ analysis
static float mean(const std::vector<float>& v, size_t a, size_t b) {
	if (b <= a)
		return 0.f;
	double s = 0;
	for (size_t i = a; i < b && i < v.size(); i++)
		s += v[i];
	return (float) (s / (b - a));
}

static float percentile(std::vector<float> v, float q) {
	if (v.empty())
		return 0.f;
	size_t k = std::min(v.size() - 1, (size_t) (q * (v.size() - 1)));
	std::nth_element(v.begin(), v.begin() + k, v.end());
	return v[k];
}

void analyse(const Audio& a, Analysis& an) {
	an = Analysis();
	an.sr = a.sr;
	an.hop = a.sr > 60000 ? 1024 : 512;
	const int hop = an.hop;
	size_t n = a.frames();
	size_t H = n / hop;
	if (H < 400)
		return;
	// ---- band energies per hop
	Biquad lp1, lp2, hm1, lm1, hh1, hh2;
	lp1.lp(150, a.sr), lp2.lp(150, a.sr);
	hm1.hp(200, a.sr), lm1.lp(2500, a.sr);
	hh1.hp(5000, a.sr), hh2.hp(5000, a.sr);
	an.eLow.resize(H), an.eMid.resize(H), an.eHigh.resize(H);
	for (size_t h = 0; h < H; h++) {
		double sl = 0, sm = 0, sh = 0;
		for (int k = 0; k < hop; k++) {
			size_t i = h * hop + k;
			float x = a.R.empty() ? a.L[i] : 0.5f * (a.L[i] + a.R[i]);
			float l = lp2.process(lp1.process(x));
			float m = lm1.process(hm1.process(x));
			float hi = hh2.process(hh1.process(x));
			sl += l * l, sm += m * m, sh += hi * hi;
		}
		an.eLow[h] = (float) (sl / hop), an.eMid[h] = (float) (sm / hop), an.eHigh[h] = (float) (sh / hop);
	}
	// ---- onset strength per band: positive difference of log energy (against the max of the two hops before)
	auto flux = [&](const std::vector<float>& e, std::vector<float>& f) {
		f.assign(H, 0.f);
		float floorE = std::max(1e-9f, percentile(e, 0.5f) * 0.01f);
		for (size_t h = 2; h < H; h++) {
			float prev = std::max(e[h - 1], e[h - 2]);
			float d = std::log(e[h] + floorE) - std::log(prev + floorE);
			f[h] = d > 0 ? d : 0.f;
		}
	};
	flux(an.eLow, an.fLow), flux(an.eMid, an.fMid), flux(an.eHigh, an.fHigh);
	an.nov.resize(H);
	for (size_t h = 0; h < H; h++)
		an.nov[h] = 1.2f * an.fLow[h] + 1.0f * an.fMid[h] + 0.7f * an.fHigh[h];
	{
		double s = 0;
		for (size_t h = 0; h < H; h++)
			s += an.eLow[h] + an.eMid[h] + an.eHigh[h];
		an.globalE = (float) (s / H) + 1e-12f;
	}
	// ---- tempo: autocorrelation of the (mean-free) onset strength, 60..180 BPM, a soft preference around 105
	float fps = a.sr / hop;
	std::vector<float> nz(an.nov);
	float mu = mean(nz, 0, H);
	for (auto& v : nz)
		v -= mu;
	// 70..140 BPM: what is sampled; faster records count in half time, slower ones in double time
	int lagMin = (int) std::floor(fps * 60.f / 140.f), lagMax = (int) std::ceil(fps * 60.f / 70.f);
	std::vector<double> ac(lagMax + 2, 0.0);
	if ((size_t) lagMax + 2 >= H)
		return;
	for (int L = lagMin - 1; L <= lagMax + 1; L++) {
		double s = 0;
		for (size_t h = L; h < H; h++)
			s += nz[h] * nz[h - L];
		ac[L] = s / (H - L);
	}
	double best = -1e30;
	int bestL = lagMin;
	for (int L = lagMin; L <= lagMax; L++) {
		double bpm = 60.0 * fps / L;
		double w = std::exp(-0.5 * std::pow(std::log2(bpm / 105.0) / 0.9, 2));
		// a beat lag also has peaks at 2L (bar structure): reward it a little
		double v = ac[L];
		v *= w;
		if (v > best)
			best = v, bestL = L;
	}
	double period = bestL;
	if (bestL > lagMin && bestL < lagMax) { // parabolic refinement
		double y0 = ac[bestL - 1], y1 = ac[bestL], y2 = ac[bestL + 1];
		double d = y0 - 2 * y1 + y2;
		if (d < 0)
			period += 0.5 * (y0 - y2) / d;
	}
	an.bpm = (float) (60.0 * fps / period);
	// ---- beats: dynamic programming (Ellis 2007)
	{
		float sd = 0;
		for (float v : nz)
			sd += v * v;
		sd = std::sqrt(sd / H) + 1e-9f;
		std::vector<double> score(H), on(H);
		std::vector<int> back(H, -1);
		for (size_t h = 0; h < H; h++)
			on[h] = an.nov[h] / sd;
		const double alpha = 120.0;
		int lo = (int) std::round(period * 0.6), hi = (int) std::round(period * 1.6);
		for (size_t h = 0; h < H; h++) {
			double bestS = 0;
			int bi = -1;
			for (int d = lo; d <= hi; d++) {
				if ((int) h - d < 0)
					break;
				double pen = std::log(d / period);
				double s = score[h - d] - alpha * pen * pen;
				if (bi < 0 || s > bestS)
					bestS = s, bi = (int) h - d;
			}
			score[h] = on[h] + (bi >= 0 ? std::max(0.0, bestS) : 0.0);
			back[h] = (bi >= 0 && bestS > 0) ? bi : -1;
		}
		// the end: the best score in the last period
		size_t endH = H - 1;
		double bs = -1;
		for (size_t h = (H > (size_t) period * 2 ? H - (size_t) period * 2 : 0); h < H; h++)
			if (score[h] > bs)
				bs = score[h], endH = h;
		std::vector<int> bt;
		for (int h = (int) endH; h >= 0; h = back[h]) {
			bt.push_back(h);
			if (back[h] < 0)
				break;
		}
		std::reverse(bt.begin(), bt.end());
		// refine each beat to the strongest onset within ±2 hops, in samples
		for (int b : bt) {
			int bi = b;
			for (int k = -2; k <= 2; k++)
				if (b + k >= 0 && b + k < (int) H && an.nov[b + k] > an.nov[bi])
					bi = b + k;
			an.beats.push_back((double) bi * hop);
		}
	}
	if (an.beats.size() < 9)
		return;
	// ---- downbeats: kick on 1 (and 3), snare on 2 and 4
	{
		double bestP = -1;
		for (int ph = 0; ph < 4; ph++) {
			double s = 0;
			for (size_t i = 0; i < an.beats.size(); i++) {
				int h = (int) (an.beats[i] / hop);
				if (h >= (int) H)
					continue;
				int k = ((int) i - ph) % 4;
				if (k < 0)
					k += 4;
				if (k == 0)
					s += 1.5 * an.fLow[h];
				else if (k == 2)
					s += 0.5 * an.fLow[h];
				else
					s += 0.8 * an.fMid[h] + 0.3 * an.fHigh[h];
			}
			if (s > bestP)
				bestP = s, an.downPhase = ph;
		}
	}
	// ---- loop places per BARS and FIND
	{
		// normalise the band strengths by the whole record
		float mL = mean(an.fLow, 0, H) + 1e-6f, mM = mean(an.fMid, 0, H) + 1e-6f, mH = mean(an.fHigh, 0, H) + 1e-6f;
		float eMidMean = mean(an.eMid, 0, H) + 1e-12f;
		std::vector<float> energy(H);
		for (size_t h = 0; h < H; h++)
			energy[h] = an.eLow[h] + an.eMid[h] + an.eHigh[h];
		float eMed = percentile(energy, 0.5f);
		std::mt19937 rng(77);
		const int BARS[3] = {1, 2, 4};
		for (int bi = 0; bi < 3; bi++) {
			int nb = 4 * BARS[bi];
			std::vector<Place> all[NUM_FIND];
			for (size_t b = 0; b + nb < an.beats.size(); b++) {
				if ((((int) b - an.downPhase) % 4 + 4) % 4 != 0)
					continue;
				size_t h0 = (size_t) (an.beats[b] / hop), h1 = (size_t) (an.beats[b + nb] / hop);
				if (h1 <= h0 + 4 || h1 > H)
					continue;
				float e = mean(energy, h0, h1);
				if (e < eMed * 0.25f)
					continue; // silence, a fade
				float drum = (mean(an.fLow, h0, h1) / mL + mean(an.fMid, h0, h1) / mM + mean(an.fHigh, h0, h1) / mH) / 3.f;
				float music = mean(an.eMid, h0, h1) / eMidMean / (0.5f + mean(an.fMid, h0, h1) / mM);
				// regular beats (old records drift): the spread of the beat lengths
				double s = 0, s2 = 0;
				for (int k = 0; k < nb; k++) {
					double d = an.beats[b + k + 1] - an.beats[b + k];
					s += d, s2 += d * d;
				}
				double m = s / nb, cv = std::sqrt(std::max(0.0, s2 / nb - m * m)) / std::max(1.0, m);
				float reg = (float) std::max(0.0, 1.0 - cv * 8.0);
				float loud = std::min(1.5f, e / (eMed + 1e-12f));
				Place p;
				p.beat = (int) b;
				p.score = drum * (0.6f + 0.4f * std::min(music, 2.f)) * reg * loud;
				all[F_GROOVE].push_back(p);
				p.score = drum * drum / (0.4f + music) * reg * loud;
				all[F_BREAK].push_back(p);
				p.score = music / (0.3f + drum) * (0.5f + 0.5f * reg) * loud;
				all[F_MUSIC].push_back(p);
				p.score = 0.5f + std::uniform_real_distribution<float>(0.f, 1.f)(rng) * reg;
				all[F_ANY].push_back(p);
			}
			for (int f = 0; f < NUM_FIND; f++) {
				std::vector<Place>& v = all[f];
				std::sort(v.begin(), v.end(), [](const Place& x, const Place& y) { return x.score > y.score; });
				// the best ones, not overlapping
				std::vector<Place>& out = an.places[bi][f];
				for (const Place& p : v) {
					bool clash = false;
					for (const Place& q : out)
						if (std::abs(p.beat - q.beat) < nb)
							clash = true;
					if (!clash)
						out.push_back(p);
					if (out.size() >= 11)
						break;
				}
			}
		}
	}
	an.ok = true;
}

bool makeLoop(const Analysis& an, int beat, int bars, Loop& out) {
	int nb = 4 * bars;
	if (beat < 0 || beat + nb >= (int) an.beats.size())
		return false;
	out.beatPos.assign(an.beats.begin() + beat, an.beats.begin() + beat + nb + 1);
	out.bars = bars;
	out.beat = beat;
	return true;
}

void findHits(const Analysis& an, int b, int bars, float sens, Hits& out) {
	out = Hits();
	int nb = 4 * bars;
	int S = 16 * bars;
	out.steps.assign(S, 0);
	if (!an.ok || b < 0 || b + nb >= (int) an.beats.size())
		return;
	const int hop = an.hop;
	const int HN = (int) an.eLow.size();
	// per 16th: the rise of the energy in each band at the strongest onset near the grid point (linear, not log:
	// a quiet band must not count as a hit only because it was quieter before)
	const std::vector<float>* E[3] = {&an.eLow, &an.eMid, &an.eHigh};
	std::vector<float> rise[3];
	std::vector<int> at(S);
	for (int d = 0; d < 3; d++)
		rise[d].assign(S, 0.f);
	for (int s = 0; s < S; s++) {
		int bi = b + s / 4;
		double pos = an.beats[bi] + (s % 4) / 4.0 * (an.beats[bi + 1] - an.beats[bi]);
		double win = (an.beats[bi + 1] - an.beats[bi]) / 8.0; // ±1/32
		int ha = std::max(3, (int) ((pos - win) / hop)), hb = std::min(HN - 2, (int) ((pos + win) / hop));
		int hk = ha;
		for (int k = ha; k <= hb; k++)
			if (an.nov[k] > an.nov[hk])
				hk = k;
		at[s] = hk;
		for (int d = 0; d < 3; d++) {
			const std::vector<float>& e = *E[d];
			float before = std::min(e[hk - 1], std::min(e[hk - 2], e[hk - 3]));
			float peak = std::max(e[hk], e[hk + 1]);
			rise[d][s] = std::max(0.f, peak - before);
		}
	}
	// normalised by the loop's own strong hits
	float k = 0.45f - 0.35f * std::max(0.f, std::min(1.f, sens)); // SENS 0: strict, 1: loose
	float n[3];
	for (int d = 0; d < 3; d++)
		n[d] = std::max(1e-12f, percentile(rise[d], 0.97f));
	// hats against hats: the steps that sound like one (almost nothing in the mids), else the snares would hide them
	{
		std::vector<float> hv;
		for (int s = 0; s < S; s++)
			if (rise[2][s] > 0 && rise[1][s] / (rise[1][s] + rise[2][s] + 1e-20f) < 0.3f && rise[1][s] / n[1] < 0.3f)
				hv.push_back(rise[2][s]);
		if (hv.size() >= 2)
			n[2] = std::max(1e-12f, percentile(hv, 0.9f));
	}
	float bestV[NUM_DRUMS] = {0, 0, 0};
	for (int s = 0; s < S; s++) {
		float rl = rise[0][s], rm = rise[1][s], rh = rise[2][s];
		float l = rl / n[0], m = rm / n[1], h = rh / n[2];
		// the shape of the hit: how much of it is low against mid, mid against high (raw energies)
		float lowShare = rl / (rl + rm + 1e-20f), midShare = rm / (rm + rh + 1e-20f);
#ifdef KISTE_DEBUG
		std::printf("%2d L%.2f M%.2f H%.2f  low %.2f mid %.3f\n", s, l, m, h, lowShare, midShare);
#endif
		uint8_t bits = 0;
		bool kick = l > k && lowShare > 0.45f;
		bool snare = m > k * 0.6f && midShare > 0.05f && (!kick || lowShare < 0.8f);
		bool hat = !snare && h > k * 0.5f && (midShare < 0.3f || kick);
		if (kick)
			bits |= 1 << D_KICK;
		if (snare)
			bits |= 1 << D_SNARE;
		if (hat)
			bits |= 1 << D_HAT;
		out.steps[s] = bits;
		// the clearest example of each drum: strong in its band, weak in the others
		float vk = l - 0.7f * m, vs = m - 0.5f * l, vh = h - 0.7f * (l + m);
		double pos = (double) at[s] * hop;
		if (kick && vk > bestV[D_KICK])
			bestV[D_KICK] = vk, out.best[D_KICK] = pos;
		if (snare && vs > bestV[D_SNARE])
			bestV[D_SNARE] = vs, out.best[D_SNARE] = pos;
		if (hat && vh > bestV[D_HAT])
			bestV[D_HAT] = vh, out.best[D_HAT] = pos;
	}
}

void cutOneShot(const Audio& a, double at, int drum, std::vector<float>& L, std::vector<float>& R) {
	L.clear(), R.clear();
	if (at < 0)
		return;
	const float lens[NUM_DRUMS] = {0.30f, 0.24f, 0.11f};
	size_t n = a.frames();
	// back to the start of the attack: the quietest point in the 25 ms before the onset
	long p = (long) at;
	long from = std::max(0L, p - (long) (0.025f * a.sr));
	long st = p;
	float mn = 1e9f;
	for (long i = from; i <= p && i < (long) n; i++) {
		float v = std::fabs(a.L[i]) + (a.R.empty() ? 0.f : std::fabs(a.R[i]));
		if (v < mn)
			mn = v, st = i;
	}
	size_t len = std::min(n - std::min(n, (size_t) st), (size_t) (lens[drum] * a.sr));
	if (len < 64)
		return;
	L.resize(len);
	R.resize(len);
	size_t fin = (size_t) (0.001f * a.sr), fout = len * 4 / 10;
	for (size_t i = 0; i < len; i++) {
		float g = 1.f;
		if (i < fin)
			g = (float) i / fin;
		if (i > len - fout) {
			float t = (float) (len - i) / fout;
			g *= t * t;
		}
		L[i] = a.L[st + i] * g;
		R[i] = (a.R.empty() ? a.L[st + i] : a.R[st + i]) * g;
	}
}

bool renderStretched(const Audio& a, const Loop& lp, double offsetBeats, double outLen, double semis, Audio& out) {
	double s0 = lp.srcAt(0, offsetBeats), s1 = lp.srcAt(16.0 * lp.bars, offsetBeats);
	double inLen = s1 - s0;
	if (inLen < 256 || outLen < 256)
		return false;
	double ratio = outLen / inLen;
	if (ratio < 0.2 || ratio > 5.0)
		return false;
	// context around the loop (half a beat each side), so the seams are as clean as the middle
	double ctx = inLen / (4.0 * lp.bars) * 0.5;
	long a0 = (long) std::floor(s0 - ctx), a1 = (long) std::ceil(s1 + ctx);
	int ch = a.R.empty() ? 1 : 2;
	size_t inN = (size_t) (a1 - a0);
	std::vector<std::vector<float>> in(ch, std::vector<float>(inN, 0.f));
	for (int c = 0; c < ch; c++)
		for (size_t i = 0; i < inN; i++) {
			long k = a0 + (long) i;
			if (k >= 0 && k < (long) a.frames())
				in[c][i] = c ? a.R[k] : a.L[k];
		}
	size_t outN = (size_t) std::llround(inN * ratio);
	std::vector<std::vector<float>> o(ch, std::vector<float>(outN));
	try {
		signalsmith::stretch::SignalsmithStretch<float> st;
		st.presetDefault(ch, a.sr);
		st.setTransposeSemitones((float) semis);
		std::vector<float*> ib(ch), ob(ch);
		for (int c = 0; c < ch; c++)
			ib[c] = in[c].data(), ob[c] = o[c].data();
		if (!st.exact(ib, (int) inN, ob, (int) outN))
			return false;
	}
	catch (...) {
		return false;
	}
	// cut the loop out of the stretched block
	double off = (s0 - a0) * ratio;
	size_t len = (size_t) std::llround(outLen);
	out.sr = a.sr;
	out.L.assign(len, 0.f);
	if (ch == 2)
		out.R.assign(len, 0.f);
	else
		out.R.clear();
	for (size_t i = 0; i < len; i++) {
		double p = off + i;
		out.L[i] = readAt(o[0], p);
		if (ch == 2)
			out.R[i] = readAt(o[1], p);
	}
	return true;
}

} // namespace kiste
