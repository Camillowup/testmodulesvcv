// SPDX-License-Identifier: GPL-3.0-only
// HIRN's sample folders (2.1.0): one folder per kind (Kicks, Snares … Drum Loops, Breaks), all sub folders included.
// Set by right-click; else found by itself: from SCHLAG's (BREAK's) folder up to the one named after the kind, else by
// name under the sample folder of GENRA. Reading the folders and choosing happen on a thread of its own.
#pragma once
#include "Brain.hpp"
#include <atomic>
#include <condition_variable>
#include <cstring>
#include <mutex>
#include <thread>

namespace hirn {

enum Kind { K_KICK, K_SNARE, K_CLAP, K_RIM, K_CHAT, K_OHAT, K_TOM, K_PERC, K_LOOPS, K_DLOOPS, K_BREAKS, NUM_KINDS }; // 0-7: SCHLAG's tracks
static const char* const KIND_NAME[NUM_KINDS] = {"Kicks", "Snares", "Claps", "Rims", "Hats (closed)", "Hats (open)",
                                                 "Toms", "Percussion", "Loops", "Drum Loops", "Breaks"};

/** Has the text (lower case) this word? Bounded on the left (and with `whole` on the right, an s allowed). */
inline bool hasWord(const std::string& s, const char* w, bool whole = false) {
	size_t n = std::strlen(w);
	auto let = [&](size_t i) { return i < s.size() && std::isalpha((unsigned char) s[i]); };
	for (size_t p = s.find(w); p != std::string::npos; p = s.find(w, p + 1)) {
		if (p > 0 && let(p - 1))
			continue;
		size_t e = p + n;
		if (whole && let(e) && !(s[e] == 's' && !let(e + 1)))
			continue;
		return true;
	}
	return false;
}
inline bool has(const std::string& s, const char* w) { return s.find(w) != std::string::npos; }
/** Does a folder's name say this kind? */
inline bool isKind(int k, const std::string& name) {
	std::string s = string::lowercase(name);
	bool loop = has(s, "loop");
	switch (k) {
		case K_KICK: return !loop && (hasWord(s, "kick") || has(s, "bassdrum") || has(s, "bass drum"));
		case K_SNARE: return !loop && hasWord(s, "snare");
		case K_CLAP: return !loop && hasWord(s, "clap");
		case K_RIM: return !loop && (hasWord(s, "rim", true) || hasWord(s, "rimshot") || hasWord(s, "sidestick"));
		case K_CHAT:
		case K_OHAT: return !loop && (hasWord(s, "hat", true) || hasWord(s, "hihat") || has(s, "hi-hat") || has(s, "hi hat"));
		case K_TOM: return !loop && hasWord(s, "tom", true);
		case K_PERC: return !loop && hasWord(s, "perc");
		case K_LOOPS: return loop && !has(s, "drum") && !has(s, "break");
		case K_DLOOPS: return loop && has(s, "drum");
		case K_BREAKS: return !loop && hasWord(s, "break");
	}
	return false;
}
inline bool isOpenHat(const std::string& p) {
	std::string s = string::lowercase(p);
	return hasWord(s, "open") || hasWord(s, "oh", true) || hasWord(s, "ohh", true) || hasWord(s, "ohat") || hasWord(s, "openhat") ||
	       hasWord(s, "openhihat") || hasWord(s, "hho", true);
}

/** A loop's tempo as its name says it ("Amen 170 BPM", "bpm92"), 0: not said. `sure`: with the word BPM. */
inline float nameBpm(const std::string& name, bool& sure) {
	std::string s = string::lowercase(name);
	sure = false;
	float loose = 0.f;
	for (size_t i = 0; i < s.size();) {
		if (!std::isdigit((unsigned char) s[i])) {
			i++;
			continue;
		}
		size_t e = i;
		while (e < s.size() && std::isdigit((unsigned char) s[e]))
			e++;
		if (e - i >= 2 && e - i <= 3) {
			float v = (float) std::atoi(s.substr(i, e - i).c_str());
			if (v >= 55.f && v <= 200.f) {
				size_t a = e, b = i;
				while (a < s.size() && std::strchr(" _-.", s[a]))
					a++;
				while (b > 0 && std::strchr(" _-.", s[b - 1]))
					b--;
				if (s.compare(a, 3, "bpm") == 0 || (b >= 3 && s.compare(b - 3, 3, "bpm") == 0)) {
					sure = true;
					return v;
				}
				loose = v;
			}
		}
		i = e;
	}
	return loose;
}
/** A WAV's length in seconds from its head (0: unreadable). */
inline float wavSeconds(const std::string& path) {
	FILE* f = std::fopen(path.c_str(), "rb");
	if (!f)
		return 0.f;
	uint8_t h[12], c[8], b[16];
	float sec = 0.f;
	uint32_t rate = 0;
	auto u32 = [](const uint8_t* p) { return (uint32_t) p[0] | (uint32_t) p[1] << 8 | (uint32_t) p[2] << 16 | (uint32_t) p[3] << 24; };
	if (std::fread(h, 1, 12, f) == 12 && !std::memcmp(h, "RIFF", 4) && !std::memcmp(h + 8, "WAVE", 4))
		for (int i = 0; i < 40 && std::fread(c, 1, 8, f) == 8; i++) {
			uint32_t n = u32(c + 4);
			if (!std::memcmp(c, "fmt ", 4) && n >= 16) {
				if (std::fread(b, 1, 16, f) != 16)
					break;
				rate = u32(b + 8); // bytes a second
				n -= 16;
			} else if (!std::memcmp(c, "data", 4)) {
				sec = rate ? n / (float) rate : 0.f;
				break;
			}
			if (n > 0x7ffffff0u || std::fseek(f, (long) (n + (n & 1)), SEEK_CUR) != 0)
				break;
		}
	std::fclose(f);
	return sec;
}

struct Crate {
	struct Dir {
		std::string path;
		std::vector<std::string> files; // names, as SCHLAG sorts them, at most 512 (more it does not load)
	};
	struct Ask { // a suggestion for SCHLAG and BREAK
		uint32_t kit = 0; // the tracks
		bool brk = false;
		float taste = 0.35f, bpm = 90.f;
		std::array<float, 3> ratio{{0.f, 1.f, 0.f}};
		Weights liked[8], likedBreaks;
		std::string now[8], nowBreak;
	};
	struct Answer {
		std::string file[8], brk, note;
	};

	std::thread th;
	std::mutex mx; // everything below up to the worker's own part
	std::condition_variable cv;
	std::atomic<bool> quit{false};
	std::string setDir[NUM_KINDS]; // chosen by right-click ("" by itself)
	std::string hint[NUM_KINDS];   // where SCHLAG's track / BREAK is now
	std::vector<std::string> roots; // GENRA's sample folders
	std::string shown[NUM_KINDS];  // what is used (the menu)
	int count[NUM_KINDS] = {};
	bool changed = false, scanning = false, asked = false, answered = false;
	Ask ask;
	Answer answer;
	// the worker's
	std::string root[NUM_KINDS];
	std::vector<Dir> dirs[NUM_KINDS];

	static std::string settingsPath() { return asset::user("GenraHirn/folders.json"); }
	void start() {
		json_error_t err;
		if (json_t* r = json_load_file(settingsPath().c_str(), 0, &err)) {
			for (int k = 0; k < NUM_KINDS; k++)
				setDir[k] = str(r, KIND_NAME[k]);
			json_decref(r);
		}
		th = std::thread([this]() { run(); });
	}
	~Crate() {
		{
			std::lock_guard<std::mutex> lk(mx);
			quit = true;
		}
		cv.notify_all();
		if (th.joinable())
			th.join();
	}
	void setFolder(int k, const std::string& d) {
		json_t* r = json_object();
		{
			std::lock_guard<std::mutex> lk(mx);
			setDir[k] = slashes(d);
			changed = true;
			for (int i = 0; i < NUM_KINDS; i++)
				json_object_set_new(r, KIND_NAME[i], json_string(setDir[i].c_str()));
		}
		system::createDirectories(system::getDirectory(settingsPath()));
		json_dump_file(r, settingsPath().c_str(), JSON_INDENT(1));
		json_decref(r);
		cv.notify_all();
	}
	/** Where SCHLAG's track (BREAK) reads now; only its folder of the kind counts, so another pack changes nothing. */
	void setHint(int k, const std::string& from) {
		std::string d = upTo(k, from);
		std::lock_guard<std::mutex> lk(mx);
		if (hint[k] == d || d.empty())
			return;
		hint[k] = d;
		changed = true;
		cv.notify_all();
	}
	void addRoot(const std::string& d0) {
		std::string d = slashes(d0);
		std::lock_guard<std::mutex> lk(mx);
		if (d.empty() || std::find(roots.begin(), roots.end(), d) != roots.end())
			return;
		roots.push_back(d);
		changed = true;
		cv.notify_all();
	}
	void request(const Ask& a) {
		std::lock_guard<std::mutex> lk(mx);
		ask = a, asked = true, answered = false;
		cv.notify_all();
	}
	bool take(Answer& a) {
		std::lock_guard<std::mutex> lk(mx);
		if (!answered)
			return false;
		a = answer, answered = false;
		return true;
	}

	// ---------------------------------------------------------------- the worker
	static bool isDir(const std::string& p) {
		try {
			return !p.empty() && system::isDirectory(p);
		}
		catch (std::exception&) {
			return false;
		}
	}
	static bool isFile(const std::string& p) {
		try {
			return !p.empty() && system::isFile(p);
		}
		catch (std::exception&) {
			return false;
		}
	}
	/** A folder's WAV files and sub folders (a file with another ending is not looked at twice). */
	static void list(const std::string& dir, std::vector<std::string>* wav, std::vector<std::string>* sub) {
		std::vector<std::string> es;
		try {
			es = system::getEntries(dir);
		}
		catch (std::exception&) {
			return;
		}
		static const char* const OTHER[] = {".aif", ".aiff", ".mp3", ".asd", ".txt", ".pdf", ".jpg", ".png", ".mid", ".flac", ".ogg", ".rx2", ".xpm", ".adg", ".als", ".zip", ".ini", ".nfo"};
		for (const std::string& e : es) {
			std::string x = string::lowercase(system::getExtension(e));
			if (x == ".wav") {
				if (wav && system::getFilename(e)[0] != '.')
					wav->push_back(system::getFilename(e));
			} else if (sub && std::find(std::begin(OTHER), std::end(OTHER), x) == std::end(OTHER) && isDir(e))
				sub->push_back(slashes(e));
		}
	}
	/** From a folder up: the topmost one named after the kind. */
	static std::string upTo(int k, const std::string& from) {
		std::string best, d = slashes(from);
		for (int i = 0; i < 16 && !d.empty(); i++) {
			std::string n = system::getFilename(d);
			if (!n.empty() && isKind(k, n))
				best = d;
			std::string p = slashes(system::getDirectory(d));
			if (p == d || p.empty() || p.size() >= d.size())
				break;
			d = p;
		}
		return best;
	}
	void resolve(std::string* out) {
		std::string set[NUM_KINDS], hi[NUM_KINDS];
		std::vector<std::string> rs;
		{
			std::lock_guard<std::mutex> lk(mx);
			for (int k = 0; k < NUM_KINDS; k++)
				set[k] = setDir[k], hi[k] = hint[k];
			rs = roots;
		}
		for (int k = 0; k < NUM_KINDS; k++)
			out[k] = isDir(set[k]) ? set[k] : hi[k];
		// where the ones found lie, and one above: the others are often beside them
		for (int k = 0; k < NUM_KINDS; k++)
			if (!out[k].empty()) {
				std::string p = slashes(system::getDirectory(out[k]));
				if (std::find(rs.begin(), rs.end(), p) == rs.end())
					rs.push_back(p);
			}
		bool open = false;
		for (int k = 0; k < NUM_KINDS; k++)
			open = open || out[k].empty();
		if (!open)
			return;
		float score[NUM_KINDS];
		std::string found[NUM_KINDS];
		std::fill(score, score + NUM_KINDS, 1e9f);
		for (size_t r = 0; r < rs.size(); r++) {
			std::vector<std::pair<std::string, int>> q{{rs[r], 0}};
			for (size_t i = 0; i < q.size() && i < 4000 && !quit; i++) {
				std::vector<std::string> sub;
				list(q[i].first, nullptr, &sub);
				int dep = q[i].second;
				for (const std::string& d : sub) {
					std::string n = system::getFilename(d), lo = string::lowercase(d);
					// (sorted-out folders come last)
					float s = r * 0.5f + dep * 10.f + n.size() * 0.05f + (n[0] == '_' || has(lo, "/_") ? 15.f : 0.f) +
					          (has(lo, "dopp") || has(lo, "dupl") || has(lo, "backup") || has(lo, "unklar") ? 15.f : 0.f) - (has(lo, "shot") ? 1.f : 0.f);
					for (int k = 0; k < NUM_KINDS; k++)
						if (out[k].empty() && s < score[k] && isKind(k, n))
							score[k] = s, found[k] = d;
					if (dep < 2)
						q.push_back({d, dep + 1});
				}
			}
		}
		for (int k = 0; k < NUM_KINDS; k++)
			if (out[k].empty())
				out[k] = found[k];
	}
	void scan(int k, const std::string& top) {
		dirs[k].clear();
		root[k] = top;
		int n = 0;
		std::vector<std::string> q;
		if (!top.empty())
			q.push_back(top);
		for (size_t i = 0; i < q.size() && i < 20000 && n < 200000 && !quit; i++) {
			Dir d;
			d.path = q[i];
			std::vector<std::string> sub;
			list(d.path, &d.files, &sub);
			q.insert(q.end(), sub.begin(), sub.end());
			std::sort(d.files.begin(), d.files.end(),
			          [](const std::string& a, const std::string& b) { return string::lowercase(a) < string::lowercase(b); });
			if (d.files.size() > 512)
				d.files.resize(512);
			if (k < K_LOOPS) // one-shots: a loop among them is none
				d.files.erase(std::remove_if(d.files.begin(), d.files.end(), [](const std::string& f) { return has(string::lowercase(f), "loop"); }),
				              d.files.end());
			n += (int) d.files.size();
			if (!d.files.empty())
				dirs[k].push_back(d);
			if ((i & 31) == 0 && pendingAsk())
				answerNow(); // (with what is read so far)
		}
		std::lock_guard<std::mutex> lk(mx);
		count[k] = n;
	}
	bool pendingAsk() {
		std::lock_guard<std::mutex> lk(mx);
		return asked;
	}
	static std::string any(const Dir& d) { return d.path + "/" + d.files[random::u32() % d.files.size()]; }
	/** A sample for SCHLAG's track t: one kept before in this style or its pack's neighbour, else any of the kind. */
	std::string sampleFor(int t, const Ask& a) {
		auto fits = [&](const std::string& f) {
			if (f == slashes(a.now[t]))
				return false;
			auto w = a.liked[t].find(f);
			if (w != a.liked[t].end() && w->second < -0.4f)
				return false;
			return true;
		};
		if (random::uniform() < 0.03f + 0.85f * (1.f - a.taste)) {
			std::vector<std::string> f;
			std::vector<float> w;
			for (auto& x : a.liked[t])
				if (x.second > 0.f && fits(x.first) && isFile(x.first))
					f.push_back(x.first), w.push_back(x.second);
			int i = pickBy(w, 0.6f + 2.f * a.taste);
			if (i >= 0) {
				if (random::uniform() < 0.5f)
					return f[i];
				std::string dir = slashes(system::getDirectory(f[i]));
				for (const Dir& d : dirs[t])
					if (d.path == dir)
						for (int k = 0; k < 6; k++) {
							std::string s = any(d);
							if (fits(s))
								return s;
						}
				return f[i];
			}
		}
		// the kind's own folder; RIM without one: the rims among the snares and the percussion
		const std::vector<Dir>* from = &dirs[t];
		bool rim = false;
		if (t == K_RIM && from->empty())
			from = random::uniform() < 0.7f && !dirs[K_SNARE].empty() ? &dirs[K_SNARE] : &dirs[K_PERC], rim = true;
		if (from->empty())
			return "";
		std::vector<float> w;
		for (const Dir& d : *from)
			w.push_back((float) d.files.size());
		std::string last;
		for (int k = 0; k < (rim ? 600 : 80); k++) {
			std::string s = any((*from)[std::max(0, pickBy(w, 2.f))]); // (a big pack counts more, not all)
			if (!fits(s))
				continue;
			std::string rel = s.substr(std::min(s.size(), root[t].size()));
			if (rim) {
				if (!isKind(K_RIM, system::getFilename(s)))
					continue;
			} else if ((t == K_CHAT && isOpenHat(rel)) || (t == K_OHAT && !isOpenHat(rel))) {
				last = s;
				continue;
			}
			return s;
		}
		return rim ? "" : last;
	}
	/** How well a loop's tempo fits: 0 no, 1 fine (its reading weighted as learned). */
	static float tempoFit(const std::string& f, const Ask& a) {
		bool sure = false, sureDir = false;
		float b = nameBpm(system::getStem(f), sure);
		if (!sure) {
			float d = nameBpm(system::getFilename(system::getDirectory(f)), sureDir);
			if (sureDir)
				b = d, sure = true;
		}
		float sec = wavSeconds(f);
		if (sec < 0.9f || sec > 45.f)
			return 0.f; // a hit or a whole song
		auto whole = [&](float bpm) { // is it a number of whole bars at this tempo?
			float bars = sec * bpm / 240.f;
			for (float n : {0.5f, 1.f, 2.f, 4.f, 8.f, 16.f})
				if (std::fabs(bars / n - 1.f) < 0.03f)
					return true;
			return false;
		};
		if (b > 0.f && !sure && !whole(b))
			b = 0.f; // (a number that is no tempo)
		static const float R[3] = {0.5f, 1.f, 2.f};
		float best = 0.f, top = std::max(a.ratio[0], std::max(a.ratio[1], a.ratio[2]));
		for (int i = 0; i < 3; i++) {
			if (a.ratio[i] <= 0.f)
				continue;
			float want = a.bpm * R[i], q = 0.f;
			if (b > 0.f)
				q = std::max(0.f, 1.f - std::fabs(std::log2(b / want)) / 0.17f);
			else // from the length alone: whole bars at a tempo near the one wanted
				for (float n : {1.f, 2.f, 4.f, 8.f})
					q = std::max(q, 0.6f * std::max(0.f, 1.f - std::fabs(std::log2(240.f * n / sec / want)) / 0.12f));
			best = std::max(best, q * std::sqrt(a.ratio[i] / top));
		}
		return best;
	}
	std::string breakFor(const Ask& a) {
		std::vector<std::string> f;
		std::vector<float> w;
		if (random::uniform() < 0.03f + 0.8f * (1.f - a.taste))
			for (auto& x : a.likedBreaks)
				if (x.second > 0.f && x.first != slashes(a.nowBreak) && isFile(x.first)) {
					float q = tempoFit(x.first, a);
					std::string dir = slashes(system::getDirectory(x.first)); // and a neighbour of its pack
					f.push_back(x.first), w.push_back(x.second * q);
					for (int k : {K_DLOOPS, K_BREAKS})
						for (const Dir& d : dirs[k])
							if (d.path == dir)
								for (int i = 0; i < 4; i++) {
									std::string s = any(d);
									if (s != x.first && s != slashes(a.nowBreak))
										f.push_back(s), w.push_back(0.4f * x.second * tempoFit(s, a));
								}
				}
		int i = pickBy(w, 0.6f + 2.f * a.taste);
		if (i >= 0)
			return f[i];
		std::vector<const Dir*> ds;
		std::vector<float> dw;
		for (int k : {K_DLOOPS, K_BREAKS})
			for (const Dir& d : dirs[k])
				ds.push_back(&d), dw.push_back((float) d.files.size());
		f.clear(), w.clear();
		if (ds.empty())
			return "";
		for (int k = 0; k < 160 && f.size() < 6; k++) {
			std::string s = any(*ds[std::max(0, pickBy(dw, 2.f))]);
			auto l = a.likedBreaks.find(s);
			if (s == slashes(a.nowBreak) || (l != a.likedBreaks.end() && l->second < -0.4f))
				continue;
			float q = tempoFit(s, a);
			if (q > 0.f)
				f.push_back(s), w.push_back(q);
		}
		i = pickBy(w, 0.5f + a.taste);
		return i >= 0 ? f[i] : "";
	}
	void answerNow() {
		Ask a;
		{
			std::lock_guard<std::mutex> lk(mx);
			if (!asked)
				return;
			a = ask;
			asked = false;
		}
		Answer r;
		for (int t = 0; t < 8; t++)
			if ((a.kit >> t) & 1)
				r.file[t] = sampleFor(t, a);
		if (a.brk)
			r.brk = breakFor(a);
		std::lock_guard<std::mutex> lk(mx);
		if (asked)
			return; // a newer one waits
		answer = r, answered = true;
	}
	void run() {
		while (!quit) {
			bool ch;
			{
				std::unique_lock<std::mutex> lk(mx);
				cv.wait(lk, [&]() { return quit || changed || asked; });
				if (quit)
					return;
				ch = changed;
				changed = false;
				scanning = ch;
			}
			if (ch) {
				std::string want[NUM_KINDS];
				resolve(want);
				{
					std::lock_guard<std::mutex> lk(mx);
					for (int k = 0; k < NUM_KINDS; k++)
						shown[k] = want[k];
				}
				for (int k = 0; k < NUM_KINDS && !quit; k++)
					if (want[k] != root[k] && k != K_OHAT) {
						if (k == K_LOOPS) { // KISTE takes its loops itself: only the folder is needed
							root[k] = want[k];
							continue;
						}
						scan(k, want[k]);
					}
				// one folder for both hats: read once
				if (want[K_OHAT] == root[K_CHAT])
					dirs[K_OHAT] = dirs[K_CHAT], root[K_OHAT] = root[K_CHAT];
				else if (want[K_OHAT] != root[K_OHAT])
					scan(K_OHAT, want[K_OHAT]);
				std::lock_guard<std::mutex> lk(mx);
				count[K_OHAT] = 0;
				for (const Dir& d : dirs[K_OHAT])
					count[K_OHAT] += (int) d.files.size();
				scanning = false;
			}
			answerNow();
		}
	}
};

} // namespace hirn
