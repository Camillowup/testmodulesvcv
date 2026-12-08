// SPDX-License-Identifier: GPL-3.0-only
// BEBEN – wavetables for the TOP layer's WAVETABLE model: five built-in bass tables (made here, additive) and WAV
// files from a folder of the user's (2048 samples per frame, as Serum and Vital write them). Plain C++ without Rack.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

namespace beben {

static const int WT_LEN = 2048;

/** A wavetable: frames of WT_LEN samples, each normalised to ±1. */
struct Table {
	std::string name;
	int frames = 0;
	std::vector<float> data; // frames * WT_LEN
	/** One sample: frame position pos (0..1, between frames blended), phase 0..1. */
	float read(float pos, float phase) const {
		if (frames <= 0)
			return 0.f;
		float fp = std::max(0.f, std::min(1.f, pos)) * (float) (frames - 1);
		int f0 = (int) fp;
		int f1 = std::min(frames - 1, f0 + 1);
		float ff = fp - (float) f0;
		float x = phase * (float) WT_LEN;
		int i0 = (int) x & (WT_LEN - 1);
		int i1 = (i0 + 1) & (WT_LEN - 1);
		float fx = x - std::floor(x);
		const float* a = &data[(size_t) f0 * WT_LEN];
		const float* b = &data[(size_t) f1 * WT_LEN];
		float va = a[i0] + (a[i1] - a[i0]) * fx;
		float vb = b[i0] + (b[i1] - b[i0]) * fx;
		return va + (vb - va) * ff;
	}
	void normalise() {
		for (int f = 0; f < frames; f++) {
			float* p = &data[(size_t) f * WT_LEN];
			float mean = 0.f, pk = 0.f;
			for (int i = 0; i < WT_LEN; i++)
				mean += p[i];
			mean /= WT_LEN;
			for (int i = 0; i < WT_LEN; i++)
				p[i] -= mean, pk = std::max(pk, std::fabs(p[i]));
			if (pk > 1e-6f)
				for (int i = 0; i < WT_LEN; i++)
					p[i] /= pk;
		}
	}
};

/** The built-in tables (made once): GROWL, NEURO, VOWEL, METAL, DIGITAL. */
inline const std::vector<std::shared_ptr<Table>>& builtins() {
	static std::vector<std::shared_ptr<Table>> t;
	if (!t.empty())
		return t;
	const float PI2 = 6.28318530718f;
	const int FR = 16, H = 48;
	const char* names[5] = {"GROWL", "NEURO", "VOWEL", "METAL", "DIGITAL"};
	for (int k = 0; k < 5; k++) {
		auto tb = std::make_shared<Table>();
		tb->name = names[k];
		tb->frames = FR;
		tb->data.assign((size_t) FR * WT_LEN, 0.f);
		for (int f = 0; f < FR; f++) {
			float u = (float) f / (FR - 1);
			float* p = &tb->data[(size_t) f * WT_LEN];
			for (int h = 1; h <= H; h++) {
				float a = 0.f;
				switch (k) {
					case 0: { // a saw whose upper harmonics open into a nasal band as the frames go on
						float band = std::exp(-0.5f * std::pow((h - (3.f + 22.f * u)) / (2.f + 4.f * u), 2.f));
						a = (1.f / h) * (1.f - u) + band * (0.6f / std::sqrt((float) h)) * u + (h == 1 ? 0.3f : 0.f);
						break;
					}
					case 1: { // FM-like spectra: sidebands spreading with the frame
						float idx = 0.5f + 6.f * u;
						a = std::fabs(std::sin(h * 0.9f + idx)) * std::exp(-h / (4.f + 14.f * u)) * (h % 2 ? 1.f : 0.6f + 0.4f * u);
						break;
					}
					case 2: { // vowels: two formants moving from O over A to I
						float f1 = 3.f + 6.f * u, f2 = 8.f + 22.f * u;
						a = 0.35f / h + std::exp(-0.5f * std::pow((h - f1) / 1.6f, 2.f)) + 0.7f * std::exp(-0.5f * std::pow((h - f2) / 2.4f, 2.f));
						break;
					}
					case 3: { // odd partials, the upper ones swelling: hollow to metallic
						a = (h % 2 ? 1.f : 0.15f * u) * std::pow((float) h, -1.2f + 1.0f * u) * (h > 20 ? u : 1.f);
						break;
					}
					default: { // steps: a square that loses and gains harmonics in hard blocks
						int keep = 1 + (int) (u * 7.f) * 6;
						a = (h % 2 && h <= keep) ? 1.f / h : (h <= keep ? 0.3f / h : 0.f);
						break;
					}
				}
				if (a == 0.f)
					continue;
				float ph = (k == 1 || k == 3) ? 0.f : 0.5f * h;
				for (int i = 0; i < WT_LEN; i++)
					p[i] += a * std::sin(PI2 * h * (float) i / WT_LEN + ph);
			}
			if (k == 4) // DIGITAL: a few steps of quantisation, more with the frame
				for (int i = 0; i < WT_LEN; i++) {
					float q = 4.f + 28.f * (1.f - u);
					p[i] = std::round(p[i] * q) / q;
				}
		}
		tb->normalise();
		t.push_back(tb);
	}
	return t;
}

/** A WAV file as a wavetable (PCM 8/16/24/32 or float 32, mono or the mean of the channels). Null if it cannot be
 *  read; a file shorter than one frame becomes a single frame (resampled). */
inline std::shared_ptr<Table> loadWav(const std::string& path, const std::string& name) {
	FILE* f = std::fopen(path.c_str(), "rb");
	if (!f)
		return nullptr;
	std::vector<uint8_t> b;
	uint8_t buf[65536];
	size_t n;
	while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0 && b.size() < (64u << 20))
		b.insert(b.end(), buf, buf + n);
	std::fclose(f);
	if (b.size() < 44 || std::memcmp(&b[0], "RIFF", 4) || std::memcmp(&b[8], "WAVE", 4))
		return nullptr;
	auto u16 = [&](size_t o) { return (int) (b[o] | (b[o + 1] << 8)); };
	auto u32 = [&](size_t o) { return (uint32_t) (b[o] | (b[o + 1] << 8) | (b[o + 2] << 16) | ((uint32_t) b[o + 3] << 24)); };
	int fmt = 0, ch = 1, bits = 16;
	size_t dataOff = 0, dataLen = 0;
	for (size_t o = 12; o + 8 <= b.size();) {
		uint32_t len = u32(o + 4);
		if (!std::memcmp(&b[o], "fmt ", 4) && o + 24 <= b.size()) {
			fmt = u16(o + 8), ch = std::max(1, u16(o + 10)), bits = u16(o + 22);
			if (fmt == 0xFFFE && o + 34 <= b.size())
				fmt = u16(o + 32);
		} else if (!std::memcmp(&b[o], "data", 4)) {
			dataOff = o + 8, dataLen = std::min<size_t>(len, b.size() - dataOff);
			break;
		}
		o += 8 + len + (len & 1);
	}
	if (!dataOff || !(fmt == 1 || fmt == 3))
		return nullptr;
	int bps = bits / 8;
	if (bps < 1 || bps > 4 || (fmt == 3 && bits != 32))
		return nullptr;
	size_t frames = dataLen / (size_t) (bps * ch);
	std::vector<float> x(frames);
	for (size_t i = 0; i < frames; i++) {
		float s = 0.f;
		for (int c = 0; c < ch; c++) {
			const uint8_t* p = &b[dataOff + (i * ch + c) * bps];
			float v;
			if (fmt == 3) {
				float fv;
				std::memcpy(&fv, p, 4);
				v = fv;
			} else if (bps == 1)
				v = ((int) p[0] - 128) / 128.f;
			else if (bps == 2)
				v = (int16_t) (p[0] | (p[1] << 8)) / 32768.f;
			else if (bps == 3)
				v = (int32_t) ((uint32_t) (p[0] << 8 | p[1] << 16 | p[2] << 24)) / 2147483648.f;
			else
				v = (int32_t) (p[0] | p[1] << 8 | p[2] << 16 | (uint32_t) p[3] << 24) / 2147483648.f;
			s += v;
		}
		x[i] = s / ch;
	}
	if (x.empty())
		return nullptr;
	auto t = std::make_shared<Table>();
	t->name = name;
	if (x.size() < (size_t) WT_LEN) { // a single cycle of another length: stretched to one frame
		t->frames = 1;
		t->data.resize(WT_LEN);
		for (int i = 0; i < WT_LEN; i++) {
			float p = (float) i * x.size() / WT_LEN;
			size_t i0 = (size_t) p, i1 = (i0 + 1) % x.size();
			t->data[i] = x[i0] + (x[i1] - x[i0]) * (p - i0);
		}
	} else {
		t->frames = (int) std::min<size_t>(256, x.size() / WT_LEN);
		t->data.assign(x.begin(), x.begin() + (size_t) t->frames * WT_LEN);
	}
	t->normalise();
	return t;
}

} // namespace beben
