// SPDX-License-Identifier: GPL-3.0-only
// ERREGER's engine on its own (needs your own firmware, so not part of the build):
//   engine_test LIBRARY FIRMWARE [PRESET.xpl …]   -> boots, plays a chord with each preset, writes N.wav, prints levels
#include "../engine/ErregerEngine.h"
#include "../src/PresetFile.hpp"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <dlfcn.h>
#include <fstream>
#include <iterator>
#include <thread>
#include <vector>

typedef std::vector<uint8_t> Bytes;
static Bytes read(const char* p) {
	std::ifstream f(p, std::ios::binary);
	return Bytes(std::istreambuf_iterator<char>(f), {});
}
static void wav(const std::string& name, const std::vector<float>& v, int sr) {
	std::vector<int16_t> s(v.size());
	for (size_t i = 0; i < v.size(); i++)
		s[i] = (int16_t) (32767 * std::fmax(-1.f, std::fmin(1.f, v[i])));
	uint32_t n = s.size() * 2, r = n + 36, sixteen = 16, br = sr * 4, rate = sr;
	uint16_t pcm = 1, ch = 2, al = 4, bits = 16;
	std::ofstream f(name, std::ios::binary);
	auto w = [&](const void* p, size_t k) { f.write((const char*) p, k); };
	w("RIFF", 4), w(&r, 4), w("WAVEfmt ", 8), w(&sixteen, 4), w(&pcm, 2), w(&ch, 2), w(&rate, 4), w(&br, 4), w(&al, 2), w(&bits, 2);
	w("data", 4), w(&n, 4), w(s.data(), n);
}

int main(int argc, char** argv) {
	void* h = dlopen(argv[1], RTLD_NOW);
	if (!h) {
		std::printf("%s\n", dlerror());
		return 1;
	}
	const ErApi* a = ((ErGetApi) dlsym(h, "erregerApi"))();
	Bytes rom = read(argv[2]);
	char err[200] = "";
	auto now = [] { return std::chrono::steady_clock::now(); };
	auto t0 = now();
	const float SR = 48000.f;
	void* e = a->create(rom.data(), rom.size(), SR, err, sizeof err);
	std::printf("boot %.1f s %s\n", std::chrono::duration<double>(now() - t0).count(), err);
	if (!e)
		return 1;
	a->setLatency(e, 2);
	uint8_t p[ER_PRESET];
	int factory = a->romPresets(e);
	std::printf("factory presets %d: %s\n", factory, a->romPreset(e, 0, p) ? presetName(p).c_str() : "-");
	float in[2][ER_BLOCK] = {}, out[ER_OUTS][ER_BLOCK];
	const float* ip[2] = {in[0], in[1]};
	float* op[ER_OUTS];
	for (int i = 0; i < ER_OUTS; i++)
		op[i] = out[i];
	ErTransport tr{120.f, 1, 0.0};
	auto play = [&](float seconds, std::vector<ErMidi> first, std::vector<float>* rec, float* peak) {
		auto start = now();
		int blocks = (int) (seconds * SR / ER_BLOCK);
		for (int b = 0; b < blocks; b++) {
			std::this_thread::sleep_until(start + std::chrono::duration<double>(b * ER_BLOCK / (double) SR));
			a->block(e, ip, op, b ? nullptr : first.data(), b ? 0 : (int) first.size(), &tr);
			tr.ppq += ER_BLOCK / SR * 2.0;
			for (int c = 0; c < ER_OUTS; c++)
				for (int i = 0; i < ER_BLOCK; i++)
					peak[c] = std::fmax(peak[c], std::fabs(out[c][i]));
			if (rec)
				for (int i = 0; i < ER_BLOCK; i++)
					rec->push_back(out[0][i]), rec->push_back(out[1][i]);
		}
	};
	float pk[ER_OUTS] = {};
	play(1.f, {}, nullptr, pk);
	for (int n = 3; n < argc; n++) {
		Bytes x = read(argv[n]);
		if (!parseXpl(std::string(x.begin(), x.end()), p)) {
			std::printf("%s: not readable\n", argv[n]);
			continue;
		}
		a->setPreset(e, p);
		float d[ER_OUTS] = {}, k[ER_OUTS] = {}, tail[ER_OUTS] = {};
		play(0.5f, {}, nullptr, d);
		std::vector<float> rec;
		play(2.f, {{0x90, 48, 100, 0}, {0x90, 60, 100, 10}, {0x90, 67, 100, 20}}, &rec, k);
		int late0 = a->late(e);
		// the cutoff closes: a byte of the edit buffer reaches the sound
		a->setByte(e, 40, 10);
		a->setByte(e, 41, 10);
		float cut[ER_OUTS] = {};
		play(0.5f, {}, &rec, cut);
		play(1.5f, {{0x80, 48, 0, 0}, {0x80, 60, 0, 0}, {0x80, 67, 0, 0}}, &rec, tail);
		wav(std::to_string(n - 2) + ".wav", rec, (int) SR);
		std::printf("%-11s peaks 1:%.3f/%.3f 2:%.3f 3:%.3f load %.0f%% late %d\n", presetName(p).c_str(), k[0], k[1], k[2], k[4],
		            100 * a->load(e), a->late(e) - late0);
	}
	auto count = [](void* u, const uint8_t* q) {
		int* c = (int*) u;
		if (*c < 3)
			std::printf("  bank: %s\n", presetName(q).c_str());
		(*c)++;
	};
	if (const char* bank = getenv("BANK")) {
		Bytes x = read(bank);
		int c = 0;
		std::printf("bank presets %d\n", a->parseBank(x.data(), x.size(), count, &c));
	}
	a->destroy(e);
	std::puts("done");
}
