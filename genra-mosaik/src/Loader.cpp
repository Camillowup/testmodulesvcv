// SPDX-License-Identifier: GPL-3.0-only
#define DR_WAV_IMPLEMENTATION
#define DR_MP3_IMPLEMENTATION
#define DR_FLAC_IMPLEMENTATION
#define DR_WAV_NO_STDIO
#define DR_MP3_NO_STDIO
#define DR_FLAC_NO_STDIO
#include "../dep/dr_flac.h"
#include "../dep/dr_mp3.h"
#include "../dep/dr_wav.h"
#include "Loader.hpp"
#include <algorithm>
#include <cstring>
#include <sys/stat.h>

namespace mosaik {

const char* const STEM_NAMES[NUM_STEMS] = {"FULL", "VOCAL", "BASS", "OTHER"};

bool isAudioFile(const std::string& path) {
	std::string e = string::lowercase(system::getExtension(path));
	return e == ".wav" || e == ".mp3" || e == ".flac";
}

uint64_t stamp(const std::string& path) {
#ifdef _WIN32
	struct _stat64 s;
	if (_wstat64(string::UTF8toUTF16(path).c_str(), &s) != 0)
		return 0;
#else
	struct stat s;
	if (stat(path.c_str(), &s) != 0)
		return 0;
#endif
	return ((uint64_t) s.st_mtime * 1000003u) ^ (uint64_t) s.st_size ^ 1u << 31;
}

std::vector<std::string> listFolder(const std::string& dir, int max) {
	std::vector<std::string> r;
	try {
		for (const std::string& p : system::getEntries(dir, 3))
			if (isAudioFile(p) && system::isFile(p))
				r.push_back(p);
	}
	catch (std::exception& e) {
	}
	std::sort(r.begin(), r.end());
	if ((int) r.size() > max)
		r.resize(max);
	return r;
}

bool decode(const std::string& path, Audio& out, std::string& err, double maxSeconds) {
	std::vector<uint8_t> d;
	try {
		if (system::getFileSize(path) > (uint64_t) 1 << 30) {
			err = "FILE TOO LARGE";
			return false;
		}
		d = system::readFile(path);
	}
	catch (std::exception& e) {
		err = "FILE NOT FOUND";
		return false;
	}
	unsigned ch = 0, sr = 0;
	uint64_t n = 0;
	float* p = nullptr;
	int kind = 0;
	auto is = [&](size_t at, const char* s) { return d.size() >= at + 4 && !std::memcmp(d.data() + at, s, 4); };
	if (is(0, "fLaC"))
		kind = 1;
	else if (is(0, "RIFF") || is(0, "RF64"))
		kind = 2;
	if (kind == 1) {
		drflac_uint64 k = 0;
		p = drflac_open_memory_and_read_pcm_frames_f32(d.data(), d.size(), &ch, &sr, &k, nullptr);
		n = k;
	}
	else if (kind == 2) {
		drwav_uint64 k = 0;
		p = drwav_open_memory_and_read_pcm_frames_f32(d.data(), d.size(), &ch, &sr, &k, nullptr);
		n = k;
	}
	else {
		drmp3_config c;
		std::memset(&c, 0, sizeof(c));
		drmp3_uint64 k = 0;
		p = drmp3_open_memory_and_read_pcm_frames_f32(d.data(), d.size(), &c, &k, nullptr);
		n = k, ch = c.channels, sr = c.sampleRate;
	}
	bool ok = p && ch >= 1 && sr >= 8000 && n > 0;
	if (ok) {
		n = std::min<uint64_t>(n, (uint64_t) (maxSeconds * sr));
		out.sr = (float) sr;
		out.L.resize(n);
		out.R.resize(n);
		for (uint64_t i = 0; i < n; i++) {
			float l = p[i * ch], r = ch > 1 ? p[i * ch + 1] : l;
			out.L[i] = std::isfinite(l) ? l : 0.f;
			out.R[i] = std::isfinite(r) ? r : 0.f;
		}
	}
	else
		err = "CANNOT READ THIS FILE";
	if (p) {
		if (kind == 1)
			drflac_free(p, nullptr);
		else if (kind == 2)
			drwav_free(p, nullptr);
		else
			drmp3_free(p, nullptr);
	}
	return ok;
}

// ------------------------------------------------------------------------------------------------ KISTE
/** As KISTE names its files (kiste::safeName). */
static std::string safeName(const std::string& s) {
	std::string o;
	for (char c : s) {
		if (std::strchr("/\\:*?\"<>|", c) && c)
			c = '-';
		if ((unsigned char) c >= 32)
			o += c;
	}
	while (!o.empty() && (o.back() == ' ' || o.back() == '.'))
		o.pop_back();
	if (o.size() > 120)
		o = o.substr(0, 120);
	return o.empty() ? "record" : o;
}
static std::string str(json_t* j, const char* k) {
	json_t* v = json_object_get(j, k);
	return json_is_string(v) ? json_string_value(v) : "";
}
std::string KisteLoop::wavPath() { return asset::user("GenraKiste/to-chop/loop.wav"); }

/** Is this stem a part of the mix, at the same place? (Another loop of the same song has the same name.) */
static bool partOf(const Audio& stem, const Audio& mix) {
	double ds = stem.frames() / stem.sr, dm = mix.frames() / mix.sr;
	if (std::fabs(ds - dm) > 0.01)
		return false;
	double xy = 0, xx = 1e-9, st = mix.sr / stem.sr;
	for (size_t i = 0; i < stem.frames(); i++) {
		size_t k = (size_t) (i * st + 0.5);
		if (k >= mix.frames())
			break;
		double a = stem.L[i] + stem.R[i], b = mix.L[k] + mix.R[k];
		xy += a * b, xx += a * a;
	}
	return xy / xx > 0.35;
}

void KisteLoop::read(const Audio& full) {
	wav = wavPath();
	title.clear();
	for (std::string& s : stem)
		s.clear();
	json_error_t e;
	json_t* j = json_load_file(asset::user("GenraKiste/to-chop/loop.json").c_str(), 0, &e);
	if (!j)
		return;
	std::string artist = str(j, "artist"), song = str(j, "title");
	double bpm = json_number_value(json_object_get(j, "bpm"));
	json_decref(j);
	title = string::uppercase(artist.empty() ? song : artist + " – " + song);
	std::string keep;
	if (json_t* s = json_load_file(asset::user("GenraKiste/settings.json").c_str(), 0, &e)) {
		keep = str(s, "keepDir");
		json_decref(s);
	}
	if (keep.empty())
		keep = system::isDirectory("D:/") ? "D:/Samples/KISTE" : asset::user("GenraKiste/keep");
	std::string base = safeName((artist.empty() ? "" : artist + " - ") + song) + string::f(" %.0fbpm ", bpm);
	for (int i = VOCAL; i < NUM_STEMS; i++) {
		std::string p = system::join(keep, "Stems", base + string::lowercase(STEM_NAMES[i]) + ".wav"), err;
		Audio a;
		if (system::isFile(p) && decode(p, a, err, 120) && partOf(a, full))
			stem[i] = p;
	}
}

} // namespace mosaik
