// SPDX-License-Identifier: GPL-3.0-only
// KISTE's crates: the Internet Archive (public search and downloads, no login) and the own music folder (an index
// built once in the background, resumable). Genre and decade come from the archive's subjects and years, locally from
// the folder and file names. Worker threads only (network and disk).
#pragma once
#include <rack.hpp>
#include <atomic>
#include <mutex>
#include <random>
#include <set>
#include <thread>
#include <string>
#include <vector>

namespace kiste {

enum Genre {
	G_ALL, G_SOUL, G_FUNK, G_JAZZ, G_BLUES, G_GOSPEL, G_RNB, G_LATIN, G_REGGAE, G_DISCO, G_ROCK, G_FOLK, G_AFRO,
	G_HIPHOP, G_ELECTRONIC, G_CLASSICAL, G_COUNTRY, G_WORLD, NUM_GENRES
};
extern const char* const GENRE_NAMES[NUM_GENRES];
static const int NUM_DECADES = 14; // ALL, 1900s .. 2020s
std::string decadeName(int d);
inline int decadeStart(int d) { return d <= 0 ? 0 : 1890 + 10 * d; }

struct Meta {
	std::string file;   // where the audio is on this computer
	std::string artist, title, year, genre;
	std::string source; // "ARCHIVE" / "LOCAL"
	std::string id;     // the archive item
};

struct Query {
	int genre = 0, decade = 0;
	float rare = 0.f;
	std::string folder; // LOCAL: only below this folder of the root ("A/B", '/' between; empty: all)
};

/** Which part of the filter had to go: 0 none, 1 the decade, 2 the genre too. */
std::string loosenText(int loosen);

// ------------------------------------------------------------------------------------------------ the archive
/** Finds a record and downloads it into the cache (blocking, worker thread). `cancel` stops between steps. */
bool archiveDig(const Query& q, std::mt19937& rng, Meta& out, int& loosen, std::string& err, const std::atomic<bool>& cancel);
std::string cacheDir();
/** Keeps the newest `keep` files in the cache. */
void trimCache(size_t keep, const std::set<std::string>& inUse);

// ------------------------------------------------------------------------------------------------ the own folder
struct LocalIndex {
	struct Entry {
		std::string path;
		int8_t genre = 0;  // 0: not known
		int8_t decade = 0; // 0: not known
	};
	std::mutex mx;
	std::vector<Entry> files; // guarded by mx
	std::string root;         // guarded by mx
	std::atomic<int> count{0};
	std::atomic<bool> scanning{false}, complete{false};
	std::atomic<bool> stop{false};

	/** Load the index of `dir` (if there is one) and go on scanning where it stopped (own thread). */
	void start(const std::string& dir, bool fresh);
	void halt();
	bool pick(const Query& q, std::mt19937& rng, std::string& path, int& loosen);
	/** The folders below the root that hold music, one and two levels deep ("Punk", "Punk/UK"), sorted. */
	std::vector<std::string> folders();
	~LocalIndex() { halt(); }

  private:
	std::thread th;
	std::vector<std::string> folderCache; // guarded by mx
	size_t folderCacheFor = (size_t) -1;
	void run(std::string dir, bool fresh);
};

/** Genre and decade from a path (folder and file names). */
void classify(const std::string& path, int8_t& genre, int8_t& decade);
/** The same, but an MP3's tags win (ID3). */
void classifyFile(const std::string& path, int8_t& genre, int8_t& decade);
/** The genre a text names (a tag, an archive subject); 0: none. */
int genreOfText(const std::string& text);
int decadeOfYear(int year);
/** Artist and title from a file name "Artist - Title". */
void splitName(const std::string& path, std::string& artist, std::string& title);
bool isAudioFile(const std::string& path);
/** The path below `root`, '/' between the parts ("" if it is not below it). */
std::string relPath(const std::string& root, const std::string& path);
/** Where the index of a root folder is kept (each root its own, so switching back needs no scan). */
std::string indexPathFor(const std::string& dir);
std::string safeName(std::string s);

} // namespace kiste
