// SPDX-License-Identifier: GPL-3.0-only
// KISTE's crates: see KisteSource.hpp.
#include "KisteSource.hpp"
#include "KisteTags.hpp"
#include <fstream>
#include <sstream>

using namespace rack;

namespace kiste {

const char* const GENRE_NAMES[NUM_GENRES] = {"ALL",   "SOUL", "FUNK",  "JAZZ",   "BLUES",  "GOSPEL",     "R&B",
                                             "LATIN", "REGGAE", "DISCO", "ROCK", "FOLK", "AFRO", "HIP HOP",
                                             "ELECTRONIC", "CLASSICAL", "COUNTRY", "WORLD"};

// the words that mean a genre (archive subjects; folder and file names, lower case)
static const std::vector<std::vector<std::string>>& genreWords() {
	static const std::vector<std::vector<std::string>> w = {
	    {},
	    {"soul"},
	    {"funk"},
	    {"jazz", "swing", "bebop", "big band", "ragtime", "dixieland"},
	    {"blues"},
	    {"gospel", "spiritual"},
	    {"rhythm and blues", "rhythm & blues", "r&b", "rnb", "doo wop", "doo-wop"},
	    {"latin", "salsa", "mambo", "cumbia", "bossa", "samba", "tango", "rumba", "son cubano", "boogaloo"},
	    {"reggae", "ska", "rocksteady", "dub", "calypso"},
	    {"disco"},
	    {"rock", "psych", "surf"},
	    {"folk", "bluegrass"},
	    {"afro", "highlife", "afrobeat", "soukous", "ethio", "african"},
	    {"hip hop", "hip-hop", "hiphop", "rap", "breakbeat"},
	    {"electronic", "electro", "techno", "house", "synth", "ambient"},
	    {"classical", "orchestra", "symphony", "opera", "baroque", "piano concerto"},
	    {"country", "western", "hillbilly"},
	    {"world", "ethnic", "traditional", "international"},
	};
	return w;
}

std::string decadeName(int d) {
	if (d <= 0)
		return "ALL";
	return string::f("%dS", decadeStart(d));
}

std::string loosenText(int loosen) {
	return loosen == 1 ? "NO MATCH · DECADE OPEN" : loosen >= 2 ? "NO MATCH · ALL OPEN" : "";
}

static std::string lower(std::string s) {
	for (char& c : s)
		c = (char) std::tolower((unsigned char) c);
	return s;
}

bool isAudioFile(const std::string& path) {
	std::string e = lower(system::getExtension(path));
	return e == ".mp3" || e == ".flac" || e == ".wav";
}

std::string safeName(std::string s) {
	std::string o;
	for (char c : s) {
		if (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|')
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

void splitName(const std::string& path, std::string& artist, std::string& title) {
	std::string stem = system::getStem(path);
	// "01 - Artist - Title", "Artist - Title", "01 Title"
	size_t p = stem.find(" - ");
	if (p != std::string::npos) {
		std::string a = stem.substr(0, p), t = stem.substr(p + 3);
		bool num = !a.empty() && std::all_of(a.begin(), a.end(), [](char c) { return std::isdigit((unsigned char) c) || c == ' '; });
		if (num) {
			size_t q = t.find(" - ");
			if (q != std::string::npos)
				a = t.substr(0, q), t = t.substr(q + 3);
			else
				a = "";
		}
		artist = a, title = t;
	} else {
		title = stem;
		// the artist: the folder above the album folder, if it looks like one
		std::string dir = system::getDirectory(path);
		artist = system::getFilename(system::getDirectory(dir));
	}
}

static bool hasWord(const std::string& hay, const std::string& w) {
	size_t p = 0;
	while ((p = hay.find(w, p)) != std::string::npos) {
		bool a = p == 0 || !std::isalpha((unsigned char) hay[p - 1]);
		bool b = p + w.size() >= hay.size() || !std::isalpha((unsigned char) hay[p + w.size()]);
		if (a && b)
			return true;
		p++;
	}
	return false;
}

int genreOfText(const std::string& text) {
	std::string s = lower(text);
	const auto& gw = genreWords();
	size_t bestPos = std::string::npos;
	int best = 0;
	for (int g = 1; g < NUM_GENRES; g++)
		for (const std::string& w : gw[g]) {
			size_t p = s.find(w);
			if (p != std::string::npos && hasWord(s.substr(p > 0 ? p - 1 : 0, w.size() + 2), w) && (bestPos == std::string::npos || p < bestPos))
				bestPos = p, best = g;
		}
	return best;
}

int decadeOfYear(int year) { return year >= 1900 && year <= 2029 ? std::max(1, std::min(NUM_DECADES - 1, (year - 1890) / 10)) : 0; }

void classifyFile(const std::string& path, int8_t& genre, int8_t& decade) {
	classify(path, genre, decade);
	if (lower(system::getExtension(path)) != ".mp3")
		return;
	Tags t;
	if (!readTags(path, t))
		return;
	int g = genreOfText(t.genre);
	if (g)
		genre = (int8_t) g;
	int d = decadeOfYear(t.year);
	if (d)
		decade = (int8_t) d;
}

void classify(const std::string& path, int8_t& genre, int8_t& decade) {
	std::string s = lower(path);
	for (char& c : s)
		if (c == '\\' || c == '_')
			c = c == '\\' ? '/' : ' ';
	genre = 0, decade = 0;
	// the genre named deepest in the path wins (the album folder over the collection folder)
	size_t bestPos = 0;
	const auto& gw = genreWords();
	for (int g = 1; g < NUM_GENRES; g++)
		for (const std::string& w : gw[g]) {
			size_t p = s.rfind(w);
			if (p != std::string::npos && hasWord(s.substr(p > 0 ? p - 1 : 0, w.size() + 2), w) && p + 1 > bestPos)
				bestPos = p + 1, genre = (int8_t) g;
		}
	// the year: the last 4-digit number 1900..2029 standing alone; else "70s", "70er", "'70"
	int year = 0;
	for (size_t i = 0; i + 4 <= s.size(); i++) {
		if (!std::isdigit((unsigned char) s[i]) || (i > 0 && std::isdigit((unsigned char) s[i - 1])))
			continue;
		if (i + 4 < s.size() && std::isdigit((unsigned char) s[i + 4]))
			continue;
		bool all = true;
		for (int k = 0; k < 4; k++)
			all = all && std::isdigit((unsigned char) s[i + k]);
		if (!all)
			continue;
		int y = std::atoi(s.substr(i, 4).c_str());
		if (y >= 1900 && y <= 2029)
			year = y;
	}
	if (!year)
		for (size_t i = 0; i + 3 <= s.size(); i++) {
			if (!std::isdigit((unsigned char) s[i]) || !std::isdigit((unsigned char) s[i + 1]) ||
			    (i > 0 && std::isalnum((unsigned char) s[i - 1])) || s[i + 1] != '0')
				continue;
			std::string rest = s.substr(i + 2, 2);
			if (rest[0] == 's' || rest == "er") {
				int d = (s[i] - '0') * 10;
				year = d >= 20 ? 1900 + d : 2000 + d;
			}
		}
	if (year)
		decade = (int8_t) std::max(1, std::min(NUM_DECADES - 1, (year - 1890) / 10));
}

// ------------------------------------------------------------------------------------------------ the archive
std::string cacheDir() { return asset::user("GenraKiste/cache"); }

void trimCache(size_t keep, const std::set<std::string>& inUse) {
	std::vector<std::string> f = system::getEntries(cacheDir());
	if (f.size() <= keep)
		return;
	std::sort(f.begin(), f.end()); // the names start with the time they came
	for (size_t i = 0; i + keep < f.size(); i++)
		if (!inUse.count(f[i]))
			system::remove(f[i]);
}

static std::string jstr(json_t* o, const char* key) {
	json_t* v = json_object_get(o, key);
	if (json_is_string(v))
		return json_string_value(v);
	if (json_is_array(v) && json_array_size(v) > 0 && json_is_string(json_array_get(v, 0)))
		return json_string_value(json_array_get(v, 0));
	if (json_is_integer(v))
		return string::f("%lld", (long long) json_integer_value(v));
	return "";
}

static std::string encodePath(const std::string& s) {
	std::string o;
	for (unsigned char c : s) {
		if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~' || c == '/')
			o += (char) c;
		else
			o += string::f("%%%02X", c);
	}
	return o;
}

static double lengthSeconds(const std::string& s) {
	if (s.empty())
		return 0;
	if (s.find(':') == std::string::npos)
		return std::atof(s.c_str());
	double t = 0;
	std::stringstream ss(s);
	std::string part;
	while (std::getline(ss, part, ':'))
		t = t * 60 + std::atof(part.c_str());
	return t;
}

static std::string buildQuery(int genre, int decade) {
	std::string q = "mediatype:audio AND -collection:etree AND -collection:podcasts AND -collection:radioprograms"
	                " AND -collection:librivoxaudio AND -collection:oldtimeradio";
	if (genre > 0) {
		std::string g;
		for (const std::string& w : genreWords()[genre])
			g += std::string(g.empty() ? "" : " OR ") + "\"" + w + "\"";
		q += " AND subject:(" + g + ")";
	}
	if (decade > 0)
		q += string::f(" AND year:[%d TO %d]", decadeStart(decade), decadeStart(decade) + 9);
	return q;
}

static json_t* search(const std::string& q, int rows, int page, const std::string& sort) {
	std::string url = "https://archive.org/advancedsearch.php?q=" + network::encodeUrl(q) +
	                  "&fl%5B%5D=identifier&fl%5B%5D=title&fl%5B%5D=creator&fl%5B%5D=year&rows=" + std::to_string(rows) +
	                  "&page=" + std::to_string(page) + "&output=json";
	if (!sort.empty())
		url += "&sort%5B%5D=" + network::encodeUrl(sort);
	return network::requestJson(network::METHOD_GET, url, nullptr);
}

bool archiveDig(const Query& q, std::mt19937& rng, Meta& out, int& loosen, std::string& err, const std::atomic<bool>& cancel) {
	std::uniform_real_distribution<double> u(0.0, 1.0);
	for (loosen = 0; loosen < 3; loosen++) {
		int g = loosen >= 2 ? 0 : q.genre, d = loosen >= 1 ? 0 : q.decade;
		if (loosen == 1 && q.decade == 0)
			continue;
		if (loosen == 2 && q.genre == 0)
			continue;
		std::string query = buildQuery(g, d);
		json_t* r = search(query, 1, 1, "downloads desc");
		if (!r) {
			err = "OFFLINE";
			return false;
		}
		long found = (long) json_integer_value(json_object_get(json_object_get(r, "response"), "numFound"));
		json_decref(r);
		if (found <= 0)
			continue;
		// RARE: 0 the well-known ones (top of the downloads), 1 the deep end
		for (int tries = 0; tries < 6 && !cancel.load(); tries++) {
			long maxPos = std::min(found, 9900L);
			double x = std::pow(u(rng), 3.3 * (1.0 - q.rare) + 0.25);
			long pos = (long) (x * (maxPos - 1));
			const int ROWS = 50;
			json_t* p = search(query, ROWS, (int) (pos / ROWS) + 1, "downloads desc");
			if (!p) {
				err = "OFFLINE";
				return false;
			}
			json_t* docs = json_object_get(json_object_get(p, "response"), "docs");
			size_t n = json_array_size(docs);
			if (n == 0) {
				json_decref(p);
				continue;
			}
			json_t* doc = json_array_get(docs, std::min(n - 1, (size_t) (pos % ROWS)));
			std::string id = jstr(doc, "identifier");
			out.title = jstr(doc, "title");
			out.artist = jstr(doc, "creator");
			out.year = jstr(doc, "year");
			json_decref(p);
			if (id.empty())
				continue;
			// the item's files: an MP3 of at least 50 s
			json_t* m = network::requestJson(network::METHOD_GET, "https://archive.org/metadata/" + id, nullptr);
			if (!m)
				continue;
			json_t* files = json_object_get(m, "files");
			std::vector<std::pair<std::string, double>> mp3;
			for (size_t i = 0; i < json_array_size(files); i++) {
				json_t* f = json_array_get(files, i);
				std::string fmt = jstr(f, "format"), name = jstr(f, "name");
				if (fmt.find("MP3") == std::string::npos || jstr(f, "private") == "true")
					continue;
				double len = lengthSeconds(jstr(f, "length"));
				if (len > 0 && len < 50)
					continue;
				mp3.push_back({name, len});
			}
			json_t* md = json_object_get(m, "metadata");
			std::string subj = lower(jstr(md, "subject"));
			if (out.year.empty())
				out.year = jstr(md, "date").substr(0, 4);
			json_decref(m);
			if (mp3.empty())
				continue;
			const auto& pick = mp3[std::uniform_int_distribution<size_t>(0, mp3.size() - 1)(rng)];
			if (mp3.size() > 1) // a single side of a record: its own title
				out.title = system::getStem(pick.first);
			out.id = id;
			out.source = "ARCHIVE";
			out.genre = g > 0 ? GENRE_NAMES[g] : subj.substr(0, 24);
			system::createDirectories(cacheDir());
			std::string tail = safeName(id + "__" + system::getFilename(pick.first));
			std::string dst;
			for (const std::string& e : system::getEntries(cacheDir()))
				if (e.size() > tail.size() && e.compare(e.size() - tail.size(), tail.size(), tail) == 0)
					dst = e;
			if (dst.empty()) {
				dst = system::join(cacheDir(), string::f("%012lld__", (long long) system::getUnixTime()) + tail);
				std::string tmp = dst + ".part";
				if (!network::requestDownload("https://archive.org/download/" + encodePath(id) + "/" + encodePath(pick.first), tmp,
				                              nullptr)) {
					system::remove(tmp);
					continue;
				}
				system::rename(tmp, dst);
			}
			out.file = dst;
			return true;
		}
		if (cancel.load())
			return false;
	}
	err = "NO MATCH";
	return false;
}

// ------------------------------------------------------------------------------------------------ the own folder
std::string indexPathFor(const std::string& dir) {
	// a short name from the folder's path (FNV-1a)
	uint64_t h = 1469598103934665603ULL;
	for (unsigned char c : dir)
		h = (h ^ c) * 1099511628211ULL;
	std::string p = asset::user(string::f("GenraKiste/index-%016llx.tsv", (unsigned long long) h));
	// 2.1 kept one index for one folder: it becomes that folder's own
	std::string old = asset::user("GenraKiste/index.tsv");
	if (!system::isFile(p) && system::isFile(old)) {
		std::ifstream in(old);
		std::string line;
		bool mine = std::getline(in, line) && line == "KISTE2\t" + dir;
		in.close();
		if (mine)
			system::rename(old, p);
	}
	return p;
}

std::string relPath(const std::string& root, const std::string& path) {
	if (root.empty() || path.size() <= root.size() + 1)
		return "";
	auto norm = [](std::string s) {
		for (char& c : s)
			if (c == '\\')
				c = '/';
		return s;
	};
	std::string r = norm(root), p = norm(path);
	while (!r.empty() && r.back() == '/')
		r.pop_back();
	if (p.compare(0, r.size(), r) != 0 || p[r.size()] != '/')
		return "";
	return p.substr(r.size() + 1);
}

void LocalIndex::halt() {
	stop = true;
	if (th.joinable())
		th.join();
	stop = false;
}

void LocalIndex::start(const std::string& dir, bool fresh) {
	halt();
	{
		std::lock_guard<std::mutex> lk(mx);
		files.clear();
		root = dir;
		folderCacheFor = (size_t) -1;
	}
	count = 0;
	complete = false;
	if (dir.empty())
		return;
	scanning = true;
	th = std::thread([=]() { run(dir, fresh); });
}

void LocalIndex::run(std::string dir, bool fresh) {
	// the index on disk: "KISTE2\t<dir>", then "F\t<genre>\t<decade>\t<path>" and "D\t<dir>" for each folder finished,
	// "DONE" at the end. A scan that stopped goes on: folders marked D are not read again.
	std::set<std::string> doneDirs;
	bool finished = false;
	std::vector<Entry> found;
	const std::string indexPath = indexPathFor(dir);
	if (!fresh) {
		std::ifstream in(indexPath);
		std::string line;
		bool same = false;
		if (std::getline(in, line))
			same = line == "KISTE2\t" + dir; // (2.1: with the tags; an older index is scanned again)
		while (same && std::getline(in, line)) {
			if (line.size() > 2 && line[0] == 'F' && line[1] == '\t') {
				std::stringstream ss(line.substr(2));
				std::string g, d, p;
				std::getline(ss, g, '\t'), std::getline(ss, d, '\t'), std::getline(ss, p);
				Entry en;
				en.path = p, en.genre = (int8_t) std::atoi(g.c_str()), en.decade = (int8_t) std::atoi(d.c_str());
				found.push_back(en);
			} else if (line.size() > 2 && line[0] == 'D' && line[1] == '\t')
				doneDirs.insert(line.substr(2));
			else if (line == "DONE")
				finished = true;
		}
		if (!same)
			found.clear(), doneDirs.clear(), finished = false;
		else if (!found.empty()) {
			std::lock_guard<std::mutex> lk(mx);
			files = found;
		}
		count = (int) found.size();
	}
	if (finished) {
		complete = true;
		scanning = false;
		return;
	}
	system::createDirectories(system::getDirectory(indexPath));
	std::ofstream out;
	if (fresh || (found.empty() && doneDirs.empty())) {
		out.open(indexPath, std::ios::trunc);
		out << "KISTE2\t" << dir << "\n";
	} else
		out.open(indexPath, std::ios::app);
	// depth first; a folder is marked done after all below it
	struct Frame {
		std::string dir;
		std::vector<std::string> subs;
		size_t next = 0;
	};
	std::vector<Frame> stack;
	auto open = [&](const std::string& d) {
		Frame f;
		f.dir = d;
		std::vector<Entry> batch;
		for (const std::string& e : system::getEntries(d)) {
			if (stop)
				break;
			if (system::isDirectory(e)) {
				if (!doneDirs.count(e))
					f.subs.push_back(e);
			} else if (isAudioFile(e)) {
				Entry en;
				en.path = e;
				classifyFile(e, en.genre, en.decade); // the MP3's tags first, else folder and file names
				batch.push_back(en);
			}
		}
		std::sort(f.subs.begin(), f.subs.end());
		for (const Entry& en : batch)
			out << "F\t" << (int) en.genre << "\t" << (int) en.decade << "\t" << en.path << "\n";
		{
			std::lock_guard<std::mutex> lk(mx);
			files.insert(files.end(), batch.begin(), batch.end());
			count = (int) files.size();
		}
		stack.push_back(f);
	};
	if (!doneDirs.count(dir))
		open(dir);
	while (!stack.empty() && !stop) {
		Frame& f = stack.back();
		if (f.next < f.subs.size()) {
			std::string d = f.subs[f.next++];
			open(d);
		} else {
			out << "D\t" << f.dir << "\n";
			out.flush();
			stack.pop_back();
		}
	}
	if (!stop) {
		out << "DONE\n";
		complete = true;
	}
	scanning = false;
}

bool LocalIndex::pick(const Query& q, std::mt19937& rng, std::string& path, int& loosen) {
	std::lock_guard<std::mutex> lk(mx);
	if (files.empty())
		return false;
	std::string pre = q.folder.empty() ? "" : q.folder + "/";
	auto inFolder = [&](const Entry& e) { return pre.empty() || relPath(root, e.path).compare(0, pre.size(), pre) == 0; };
	// the folder is kept; the decade, then the genre give way
	for (loosen = 0; loosen < 3; loosen++) {
		int g = loosen >= 2 ? 0 : q.genre, d = loosen >= 1 ? 0 : q.decade;
		if ((loosen == 1 && q.decade == 0) || (loosen == 2 && q.genre == 0))
			continue;
		std::vector<size_t> c;
		for (size_t i = 0; i < files.size(); i++)
			if ((g == 0 || files[i].genre == g) && (d == 0 || files[i].decade == d) && inFolder(files[i]))
				c.push_back(i);
		if (c.empty())
			continue;
		path = files[c[std::uniform_int_distribution<size_t>(0, c.size() - 1)(rng)]].path;
		return true;
	}
	return false;
}

std::vector<std::string> LocalIndex::folders() {
	std::lock_guard<std::mutex> lk(mx);
	if (folderCacheFor == files.size())
		return folderCache;
	std::set<std::string> s;
	for (const Entry& e : files) {
		std::string r = relPath(root, e.path);
		size_t a = r.find('/');
		if (a == std::string::npos)
			continue;
		s.insert(r.substr(0, a));
		size_t b = r.find('/', a + 1);
		if (b != std::string::npos)
			s.insert(r.substr(0, b));
	}
	folderCache.assign(s.begin(), s.end());
	folderCacheFor = files.size();
	return folderCache;
}

} // namespace kiste
