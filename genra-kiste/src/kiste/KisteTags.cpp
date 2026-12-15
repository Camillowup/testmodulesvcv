// SPDX-License-Identifier: GPL-3.0-only
#include "KisteTags.hpp"
#include "KisteDsp.hpp"
#include <cstdlib>
#include <vector>

namespace kiste {

// the ID3v1 genres 0..79 (the original list and the first Winamp additions are enough for the filter)
static const char* const V1[] = {
    "Blues", "Classic Rock", "Country", "Dance", "Disco", "Funk", "Grunge", "Hip-Hop", "Jazz", "Metal", "New Age",
    "Oldies", "Other", "Pop", "R&B", "Rap", "Reggae", "Rock", "Techno", "Industrial", "Alternative", "Ska",
    "Death Metal", "Pranks", "Soundtrack", "Euro-Techno", "Ambient", "Trip-Hop", "Vocal", "Jazz+Funk", "Fusion",
    "Trance", "Classical", "Instrumental", "Acid", "House", "Game", "Sound Clip", "Gospel", "Noise", "Alternative Rock",
    "Bass", "Soul", "Punk", "Space", "Meditative", "Instrumental Pop", "Instrumental Rock", "Ethnic", "Gothic",
    "Darkwave", "Techno-Industrial", "Electronic", "Pop-Folk", "Eurodance", "Dream", "Southern Rock", "Comedy",
    "Cult", "Gangsta", "Top 40", "Christian Rap", "Pop/Funk", "Jungle", "Native American", "Cabaret", "New Wave",
    "Psychedelic", "Rave", "Showtunes", "Trailer", "Lo-Fi", "Tribal", "Acid Punk", "Acid Jazz", "Polka", "Retro",
    "Musical", "Rock & Roll", "Hard Rock"};
static const int NV1 = sizeof(V1) / sizeof(V1[0]);

static void putUtf8(std::string& o, unsigned cp) {
	if (cp < 0x80)
		o += (char) cp;
	else if (cp < 0x800)
		o += (char) (0xC0 | (cp >> 6)), o += (char) (0x80 | (cp & 0x3F));
	else if (cp < 0x10000)
		o += (char) (0xE0 | (cp >> 12)), o += (char) (0x80 | ((cp >> 6) & 0x3F)), o += (char) (0x80 | (cp & 0x3F));
	else
		o += (char) (0xF0 | (cp >> 18)), o += (char) (0x80 | ((cp >> 12) & 0x3F)), o += (char) (0x80 | ((cp >> 6) & 0x3F)),
		    o += (char) (0x80 | (cp & 0x3F));
}

/** A text frame's text (encoding byte first) as UTF-8; the first of several values. */
static std::string text(const unsigned char* p, size_t n) {
	if (n < 1)
		return "";
	int enc = p[0];
	p++, n--;
	std::string o;
	if (enc == 0) { // ISO-8859-1
		for (size_t i = 0; i < n && p[i]; i++)
			putUtf8(o, p[i]);
	} else if (enc == 3) { // UTF-8
		for (size_t i = 0; i < n && p[i]; i++)
			o += (char) p[i];
	} else { // UTF-16 with BOM (1) or big endian (2)
		bool be = enc == 2;
		size_t i = 0;
		if (enc == 1 && n >= 2) {
			if (p[0] == 0xFE && p[1] == 0xFF)
				be = true, i = 2;
			else if (p[0] == 0xFF && p[1] == 0xFE)
				be = false, i = 2;
		}
		for (; i + 1 < n; i += 2) {
			unsigned u = be ? (p[i] << 8 | p[i + 1]) : (p[i + 1] << 8 | p[i]);
			if (!u)
				break;
			if (u >= 0xD800 && u < 0xDC00 && i + 3 < n) {
				unsigned v = be ? (p[i + 2] << 8 | p[i + 3]) : (p[i + 3] << 8 | p[i + 2]);
				u = 0x10000 + ((u - 0xD800) << 10) + (v - 0xDC00);
				i += 2;
			}
			putUtf8(o, u);
		}
	}
	while (!o.empty() && (o.back() == ' ' || o.back() == '\0'))
		o.pop_back();
	return o;
}

/** "(17)", "17", "(17)Rock" or "Rock" -> the name. */
static std::string genreName(const std::string& g) {
	std::string s = g;
	if (!s.empty() && s[0] == '(') {
		size_t e = s.find(')');
		if (e != std::string::npos) {
			std::string rest = s.substr(e + 1);
			if (!rest.empty())
				return rest;
			s = s.substr(1, e - 1);
		}
	}
	bool num = !s.empty() && s.find_first_not_of("0123456789") == std::string::npos;
	if (num) {
		int i = std::atoi(s.c_str());
		return i >= 0 && i < NV1 ? V1[i] : "";
	}
	return s;
}

static int yearOf(const std::string& s) {
	for (size_t i = 0; i + 4 <= s.size(); i++) {
		int y = std::atoi(s.substr(i, 4).c_str());
		if (y >= 1890 && y <= 2099 && s.substr(i, 4).find_first_not_of("0123456789") == std::string::npos)
			return y;
	}
	return 0;
}

bool readTags(const std::string& path, Tags& t) {
	t = Tags();
	std::FILE* f = openUtf8(path, "rb");
	if (!f)
		return false;
	unsigned char h[10];
	if (std::fread(h, 1, 10, f) == 10 && h[0] == 'I' && h[1] == 'D' && h[2] == '3' && h[3] >= 2 && h[3] <= 4) {
		int ver = h[3];
		bool unsync = (h[5] & 0x80) != 0;
		long size = (long) ((h[6] & 0x7F) << 21 | (h[7] & 0x7F) << 14 | (h[8] & 0x7F) << 7 | (h[9] & 0x7F));
		long pos = 10;
		if ((h[5] & 0x40) && ver >= 3) { // an extended header: skip it
			unsigned char e[4];
			if (std::fread(e, 1, 4, f) == 4) {
				long es = ver == 4 ? (long) ((e[0] & 0x7F) << 21 | (e[1] & 0x7F) << 14 | (e[2] & 0x7F) << 7 | (e[3] & 0x7F))
				                   : (long) (e[0] << 24 | e[1] << 16 | e[2] << 8 | e[3]) + 4;
				pos += es;
				std::fseek(f, pos, SEEK_SET);
			}
		}
		int hl = ver == 2 ? 6 : 10;
		while (pos + hl <= 10 + size && !unsync) {
			unsigned char fh[10];
			if (std::fread(fh, 1, hl, f) != (size_t) hl || fh[0] == 0)
				break;
			std::string id(reinterpret_cast<char*>(fh), ver == 2 ? 3 : 4);
			long fs;
			if (ver == 2)
				fs = fh[3] << 16 | fh[4] << 8 | fh[5];
			else if (ver == 4)
				fs = (fh[4] & 0x7F) << 21 | (fh[5] & 0x7F) << 14 | (fh[6] & 0x7F) << 7 | (fh[7] & 0x7F);
			else
				fs = (long) fh[4] << 24 | fh[5] << 16 | fh[6] << 8 | fh[7];
			pos += hl;
			if (fs <= 0 || pos + fs > 10 + size)
				break;
			bool want = id == "TPE1" || id == "TIT2" || id == "TCON" || id == "TYER" || id == "TDRC" || id == "TORY" ||
			            id == "TDOR" || id == "TP1" || id == "TT2" || id == "TCO" || id == "TYE";
			bool flagged = ver >= 3 && (fh[9] & (ver == 4 ? 0x0F : 0xC0)); // compressed, encrypted …: skip
			if (want && !flagged && fs < 4096) {
				std::vector<unsigned char> d((size_t) fs);
				if (std::fread(d.data(), 1, d.size(), f) != d.size())
					break;
				std::string v = text(d.data(), d.size());
				if (id == "TPE1" || id == "TP1")
					t.artist = v;
				else if (id == "TIT2" || id == "TT2")
					t.title = v;
				else if (id == "TCON" || id == "TCO")
					t.genre = genreName(v);
				else if (!t.year || id == "TORY" || id == "TDOR")
					t.year = yearOf(v) ? yearOf(v) : t.year;
			} else
				std::fseek(f, pos + fs, SEEK_SET);
			pos += fs;
		}
	}
	// ID3v1 at the end, for what is still missing
	if (t.artist.empty() || t.title.empty() || t.genre.empty() || !t.year) {
		unsigned char v1[128];
		if (std::fseek(f, -128, SEEK_END) == 0 && std::fread(v1, 1, 128, f) == 128 && v1[0] == 'T' && v1[1] == 'A' && v1[2] == 'G') {
			auto field = [&](int at, int n) {
				std::string o;
				for (int i = 0; i < n && v1[at + i]; i++)
					putUtf8(o, v1[at + i]);
				while (!o.empty() && o.back() == ' ')
					o.pop_back();
				return o;
			};
			if (t.title.empty())
				t.title = field(3, 30);
			if (t.artist.empty())
				t.artist = field(33, 30);
			if (!t.year)
				t.year = yearOf(field(93, 4));
			if (t.genre.empty() && v1[127] < NV1)
				t.genre = V1[v1[127]];
		}
	}
	std::fclose(f);
	return t.any();
}

} // namespace kiste
