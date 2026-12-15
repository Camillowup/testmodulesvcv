// SPDX-License-Identifier: GPL-3.0-only
// The tags of an MP3: ID3v2 (2.2, 2.3, 2.4: artist, title, genre, year) and else ID3v1 at the end. Reads only what it
// needs (pictures in the tag are skipped), so a scan of many files stays quick. No Rack in here (test/kiste_test.cpp).
#pragma once
#include <string>

namespace kiste {

struct Tags {
	std::string artist, title, genre; // UTF-8
	int year = 0;
	bool any() const { return !artist.empty() || !title.empty() || !genre.empty() || year > 0; }
};

/** false: no tag (or not an MP3). */
bool readTags(const std::string& path, Tags& t);

} // namespace kiste
