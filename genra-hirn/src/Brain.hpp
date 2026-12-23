// SPDX-License-Identifier: GPL-3.0-only
// What HIRN knows (2.2.0: and per style the kinds of GENRA CHOP's tracks, BREAK's own double time, the chop tracks kept)
// (2.1.0): the styles, their tempo and folders as in 2.0.0, and now the loops kept in KISTE, the samples
// kept in SCHLAG, the loops kept in BREAK, the loop tempo against the project's (half, same, double) - all per style -
// and the patterns kept in GENRA CHOP. Two files in Rack's user folder: GenraHirn/brain.json and patterns.json.
#pragma once
#include <rack.hpp>
#include "Styles.hpp"
#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <map>
#include <string>
#include <vector>

namespace hirn {
using namespace rack;

typedef std::map<std::string, float> Weights;

inline const char* styleKey(int s) { return s >= 0 && s < NUM_STYLES ? STYLES[s].name : ""; }
inline std::string slashes(std::string s) {
	std::replace(s.begin(), s.end(), '\\', '/');
	while (s.size() > 1 && s.back() == '/')
		s.pop_back();
	return s;
}
inline std::string str(json_t* o, const char* k) {
	const char* s = json_string_value(json_object_get(o, k));
	return s ? s : "";
}
inline float numb(json_t* o, const char* k, float d = 0.f) {
	json_t* j = json_object_get(o, k);
	return json_is_number(j) ? (float) json_number_value(j) : d;
}

struct Brain {
	int moves = 0;
	float styleW[NUM_STYLES] = {};
	float bpmSum[NUM_STYLES] = {}, bpmN[NUM_STYLES] = {};
	double allSum = 0, allSq = 0, allN = 0; // every BPM kept
	Weights folders;
	// 2.1.0
	struct Loop { // a song or loop of KISTE's
		std::string style, file, title, genre, part;
		float bpm = 0.f, w = 0.f, proj = 0.f; // (proj: the project's tempo, not saved)
		int bars = 0, find = 0;
		bool local = false;
	};
	std::vector<Loop> loops;
	std::map<std::string, Weights> kits;   // "style|track" -> sample file
	std::map<std::string, Weights> breaks; // style -> loop file
	std::map<std::string, Weights> genres; // style -> KISTE's genre
	std::map<std::string, std::array<float, 3>> ratios; // style ("" all) -> half, same, double tempo
	std::map<std::string, std::array<float, 3>> brkRatios; // 2.2.0: BREAK's, apart (2.1.0 took a 170 read as 85 for "same")
	std::map<std::string, Weights> arts;   // 2.2.0: "style|track" -> the kind's number as GENRA CHOP saves it
	struct Patt {
		std::string style, js; // js: as GENRA CHOP saves a pattern
		int root = 0;
		bool minor = true, drums = true; // drums, or bass + melody + pads + chords
		bool chops = false;              // 2.2.0: the chop track (drums false), made with `sample`
		std::string sample;
		int kind() const { return chops ? 2 : drums ? 1 : 0; }
		float w = 1.f;
	};
	std::vector<Patt> patts;
	bool dirty = false, pattDirty = false;

	static std::string path() { return asset::user("GenraHirn/brain.json"); }
	static std::string pattPath() { return asset::user("GenraHirn/patterns.json"); }
	void clear() { *this = Brain(), dirty = pattDirty = true; }

	static json_t* toJson(const Weights& w) {
		json_t* o = json_object();
		for (auto& x : w)
			json_object_set_new(o, x.first.c_str(), json_real(x.second));
		return o;
	}
	static json_t* toJson(const std::map<std::string, Weights>& m) {
		json_t* o = json_object();
		for (auto& x : m)
			json_object_set_new(o, x.first.c_str(), toJson(x.second));
		return o;
	}
	static void fromJson(json_t* o, Weights& w) {
		const char* k;
		json_t* v;
		json_object_foreach(o, k, v) w[k] = (float) json_number_value(v);
	}
	static void fromJson(json_t* o, std::map<std::string, Weights>& m) {
		const char* k;
		json_t* v;
		json_object_foreach(o, k, v) fromJson(v, m[k]);
	}
	void save() {
		json_t* r = json_object();
		json_object_set_new(r, "version", json_integer(2)); // later formats read this one (and 1) and carry it over
		json_object_set_new(r, "moves", json_integer(moves));
		json_t* st = json_object();
		for (int i = 0; i < NUM_STYLES; i++)
			if (styleW[i] != 0.f || bpmN[i] > 0.f) {
				json_t* o = json_object();
				json_object_set_new(o, "w", json_real(styleW[i]));
				json_object_set_new(o, "bpmSum", json_real(bpmSum[i]));
				json_object_set_new(o, "bpmN", json_real(bpmN[i]));
				json_object_set_new(st, STYLES[i].name, o); // by name: style numbers may move one day
			}
		json_object_set_new(r, "styles", st);
		json_object_set_new(r, "allSum", json_real(allSum));
		json_object_set_new(r, "allSq", json_real(allSq));
		json_object_set_new(r, "allN", json_real(allN));
		json_object_set_new(r, "folders", toJson(folders));
		json_t* lo = json_array();
		for (const Loop& l : loops) {
			json_t* o = json_object();
			json_object_set_new(o, "style", json_string(l.style.c_str()));
			json_object_set_new(o, "file", json_string(l.file.c_str()));
			json_object_set_new(o, "title", json_string(l.title.c_str()));
			json_object_set_new(o, "genre", json_string(l.genre.c_str()));
			json_object_set_new(o, "bpm", json_real(l.bpm));
			json_object_set_new(o, "w", json_real(l.w));
			json_object_set_new(o, "bars", json_integer(l.bars));
			json_object_set_new(o, "find", json_integer(l.find));
			json_object_set_new(o, "local", json_boolean(l.local));
			json_array_append_new(lo, o);
		}
		json_object_set_new(r, "loops", lo);
		json_object_set_new(r, "kits", toJson(kits));
		json_object_set_new(r, "breaks", toJson(breaks));
		json_object_set_new(r, "genres", toJson(genres));
		json_t* ra = json_object();
		for (auto& x : ratios)
			json_object_set_new(ra, x.first.c_str(), json_pack("[fff]", x.second[0], x.second[1], x.second[2]));
		json_object_set_new(r, "ratios", ra);
		ra = json_object();
		for (auto& x : brkRatios)
			json_object_set_new(ra, x.first.c_str(), json_pack("[fff]", x.second[0], x.second[1], x.second[2]));
		json_object_set_new(r, "breakRatios", ra);
		json_object_set_new(r, "arts", toJson(arts));
		system::createDirectories(system::getDirectory(path()));
		json_dump_file(r, path().c_str(), JSON_INDENT(1));
		json_decref(r);
		dirty = false;
		if (pattDirty) {
			json_t* a = json_array();
			for (const Patt& p : patts) {
				json_t* o = json_object();
				json_object_set_new(o, "style", json_string(p.style.c_str()));
				json_object_set_new(o, "root", json_integer(p.root));
				json_object_set_new(o, "minor", json_boolean(p.minor));
				json_object_set_new(o, "drums", json_boolean(p.drums));
				if (p.chops) {
					json_object_set_new(o, "chops", json_true());
					json_object_set_new(o, "sample", json_string(p.sample.c_str()));
				}
				json_object_set_new(o, "w", json_real(p.w));
				json_object_set_new(o, "pattern", json_string(p.js.c_str()));
				json_array_append_new(a, o);
			}
			json_dump_file(a, pattPath().c_str(), JSON_COMPACT);
			json_decref(a);
			pattDirty = false;
		}
	}
	void load() {
		json_error_t err;
		if (json_t* r = json_load_file(path().c_str(), 0, &err)) {
			moves = (int) json_integer_value(json_object_get(r, "moves"));
			const char* k;
			json_t* o;
			json_object_foreach(json_object_get(r, "styles"), k, o) {
				for (int i = 0; i < NUM_STYLES; i++)
					if (std::string(STYLES[i].name) == k)
						styleW[i] = numb(o, "w"), bpmSum[i] = numb(o, "bpmSum"), bpmN[i] = numb(o, "bpmN");
			}
			allSum = json_number_value(json_object_get(r, "allSum"));
			allSq = json_number_value(json_object_get(r, "allSq"));
			allN = json_number_value(json_object_get(r, "allN"));
			fromJson(json_object_get(r, "folders"), folders);
			// (version 1, HIRN 2.0.0, ends here)
			size_t i;
			json_array_foreach(json_object_get(r, "loops"), i, o) {
				Loop l;
				l.style = str(o, "style"), l.file = str(o, "file"), l.title = str(o, "title"), l.genre = str(o, "genre");
				l.bpm = numb(o, "bpm"), l.w = numb(o, "w"), l.bars = (int) numb(o, "bars"), l.find = (int) numb(o, "find");
				l.local = json_is_true(json_object_get(o, "local"));
				loops.push_back(l);
			}
			fromJson(json_object_get(r, "kits"), kits);
			fromJson(json_object_get(r, "breaks"), breaks);
			fromJson(json_object_get(r, "genres"), genres);
			json_object_foreach(json_object_get(r, "ratios"), k, o) {
				for (int j = 0; j < 3; j++)
					ratios[k][j] = (float) json_number_value(json_array_get(o, j));
			}
			json_object_foreach(json_object_get(r, "breakRatios"), k, o) {
				for (int j = 0; j < 3; j++)
					brkRatios[k][j] = (float) json_number_value(json_array_get(o, j));
			}
			fromJson(json_object_get(r, "arts"), arts);
			json_decref(r);
		}
		if (json_t* a = json_load_file(pattPath().c_str(), 0, &err)) {
			size_t i;
			json_t* o;
			json_array_foreach(a, i, o) {
				Patt p;
				p.style = str(o, "style"), p.js = str(o, "pattern"), p.root = (int) numb(o, "root"), p.w = numb(o, "w", 1.f);
				p.minor = json_is_true(json_object_get(o, "minor")), p.drums = json_is_true(json_object_get(o, "drums"));
				p.chops = json_is_true(json_object_get(o, "chops")), p.sample = str(o, "sample");
				if (!p.js.empty())
					patts.push_back(p);
			}
			json_decref(a);
		}
	}

	/** Something kept: the style, its tempo, the folder (weight w). */
	void learn(int style, float bpm, const std::string& folder, float w) {
		if (style < 0 || style >= NUM_STYLES)
			return;
		styleW[style] += w;
		if (bpm > 20.f) {
			bpmSum[style] += bpm * w, bpmN[style] += w;
			allSum += bpm * w, allSq += bpm * bpm * w, allN += w;
		}
		if (!folder.empty())
			folders[folder] += w;
		moves++;
		dirty = true;
	}
	void judge(int style, const std::string& folder, float w) { // LIKE (+), SKIP / NEW ALL (-)
		if (style >= 0 && style < NUM_STYLES)
			styleW[style] = std::max(-2.f, styleW[style] + w);
		if (!folder.empty())
			folders[folder] = std::max(-2.f, folders[folder] + w * 0.6f);
		moves++;
		dirty = true;
	}
	float bpmOf(int s) const { return bpmN[s] > 0.5f ? bpmSum[s] / bpmN[s] : STYLES[s].bpm; }

	/** A weight in a list of at most `cap`: the least telling one goes. */
	void add(Weights& m, const std::string& k, float w, size_t cap = 80) {
		if (k.empty())
			return;
		float& x = m[k];
		x = clamp(x + w, -3.f, 40.f);
		if (m.size() > cap) {
			auto lo = m.end();
			for (auto it = m.begin(); it != m.end(); ++it)
				if (it->first != k && (lo == m.end() || std::fabs(it->second) < std::fabs(lo->second)))
					lo = it;
			if (lo != m.end())
				m.erase(lo);
		}
		dirty = true;
	}
	static std::string kitKey(int style, int track) { return std::string(styleKey(style)) + "|" + std::to_string(track); }
	void learnSample(int style, int track, const std::string& file, float w) {
		if (!file.empty())
			add(kits[kitKey(style, track)], slashes(file), w), moves++;
	}
	void learnBreak(int style, const std::string& file, float w) {
		if (!file.empty())
			add(breaks[styleKey(style)], slashes(file), w), moves++;
	}
	/** A loop at `loop` BPM used at `proj`: 170 at 85 is double time. */
	void learnRatio(int style, float loop, float proj, float w, bool brk = false) {
		auto& ratios = brk ? brkRatios : this->ratios;
		if (loop < 20.f || proj < 20.f)
			return;
		float o = std::log2(loop / proj);
		int c = (int) std::round(o);
		if (c < -1 || c > 1 || std::fabs(o - c) > 0.25f)
			return;
		for (const char* k : {styleKey(style), ""}) {
			ratios[k][c + 1] += w;
			if (!*styleKey(style))
				break;
		}
		dirty = true;
	}
	/** How much half, same and double tempo count in this style; `prior`: before anything is learned. */
	std::array<float, 3> ratioOf(int style, const std::array<float, 3>& prior, bool brk = false) const {
		const auto& ratios = brk ? brkRatios : this->ratios;
		std::array<float, 3> r = prior;
		auto s = ratios.find(styleKey(style)), a = ratios.find("");
		for (int i = 0; i < 3; i++) {
			if (s != ratios.end())
				r[i] += s->second[i];
			if (a != ratios.end())
				r[i] += 0.15f * a->second[i];
		}
		return r;
	}
	void learnLoop(int style, const Loop& in, float w) {
		if (in.file.empty())
			return;
		Loop* l = nullptr;
		for (Loop& x : loops)
			if (x.file == in.file && x.style == styleKey(style))
				l = &x;
		if (!l) {
			loops.push_back(in);
			l = &loops.back();
			l->style = styleKey(style), l->w = 0.f;
		}
		l->w = clamp(l->w + w, -3.f, 40.f);
		l->bpm = in.bpm, l->bars = in.bars, l->find = in.find;
		if (!in.genre.empty())
			add(genres[styleKey(style)], in.genre, w * 0.5f);
		if (loops.size() > 300) {
			size_t lo = 0;
			for (size_t i = 0; i + 1 < loops.size(); i++)
				if (std::fabs(loops[i].w) < std::fabs(loops[lo].w))
					lo = i;
			loops.erase(loops.begin() + lo);
		}
		moves++;
		dirty = true;
	}
	/** A pattern kept (LOCK, LIKE): at most 8 of a kind in a style, 240 in all. */
	/** The kind of a track (0 drums, 1 bass, 2 melody, 3 pads, 4 chops) he keeps in a style. */
	void learnArt(int style, int track, int art, float w) {
		if (style < 0 || style >= NUM_STYLES)
			return;
		add(arts[kitKey(style, track)], std::to_string(art), w);
	}
	/** The kind to set (INT_MIN: nothing learned). */
	int artOf(int style, int track, float taste) const;
	bool learnPatt(int style, const std::string& js, int root, bool minor, bool drums, float w, bool chops = false, const std::string& sample = "") {
		if (js.empty())
			return false;
		dirty = pattDirty = true;
		moves++;
		for (Patt& p : patts)
			if (p.drums == drums && p.chops == chops && p.style == styleKey(style) && p.js == js) {
				p.w += w;
				return false;
			}
		Patt n;
		n.style = styleKey(style), n.js = js, n.root = root, n.minor = minor, n.drums = drums, n.chops = chops, n.sample = sample, n.w = w;
		int same = 0;
		size_t oldS = patts.size();
		for (size_t i = 0; i < patts.size(); i++)
			if (patts[i].drums == drums && patts[i].chops == chops && patts[i].style == n.style) {
				same++;
				if (oldS == patts.size() || patts[i].w < patts[oldS].w)
					oldS = i;
			}
		if (same >= 8)
			patts.erase(patts.begin() + oldS);
		else if (patts.size() >= 240)
			patts.erase(patts.begin());
		patts.push_back(n);
		return true;
	}
};

/** One of the list by weight; T: the temperature (TASTE), -1: none above 0. */
inline int pickBy(const std::vector<float>& w, float T) {
	float sum = 0.f;
	std::vector<float> p(w.size());
	for (size_t i = 0; i < w.size(); i++)
		sum += p[i] = w[i] > 0.f ? std::pow(w[i], 1.f / T) : 0.f;
	if (sum <= 0.f)
		return -1;
	float r = random::uniform() * sum;
	int last = -1;
	for (size_t i = 0; i < p.size(); i++) {
		if (p[i] <= 0.f)
			continue;
		last = (int) i;
		if ((r -= p[i]) <= 0.f)
			break;
	}
	return last;
}

inline int Brain::artOf(int style, int track, float taste) const {
	auto it = arts.find(kitKey(style, track));
	if (it == arts.end())
		return INT_MIN;
	std::vector<int> k;
	std::vector<float> w;
	for (auto& x : it->second)
		k.push_back(std::atoi(x.first.c_str())), w.push_back(x.second);
	int i = pickBy(w, 0.35f + 1.2f * taste);
	return i < 0 ? INT_MIN : k[i];
}

} // namespace hirn
