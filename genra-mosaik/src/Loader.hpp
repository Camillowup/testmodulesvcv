// SPDX-License-Identifier: GPL-3.0-only
// Where MOSAIK's sound comes from: files (MP3, FLAC, WAV), a folder, or the loop playing in KISTE. KISTE (in the plugin
// GENRA CHOP) keeps its loop ready as a WAV next to a JSON with its name (written about a second after a change); its
// stems are there when they were saved (right-click › Stems). Nothing of KISTE is changed or written here.
#pragma once
#include "../genra/core/Family.hpp"
#include "MosaikDsp.hpp"

namespace mosaik {

bool isAudioFile(const std::string& path);
bool decode(const std::string& path, Audio& out, std::string& err, double maxSeconds);
/** The audio files of a folder and its subfolders, by name. */
std::vector<std::string> listFolder(const std::string& dir, int max);
/** Changes when the file does (0: not there). */
uint64_t stamp(const std::string& path);

enum Stem { FULL, VOCAL, BASS, OTHER, NUM_STEMS };
extern const char* const STEM_NAMES[NUM_STEMS];

struct KisteLoop {
	std::string wav;
	std::string title; // "ARTIST – TITLE"
	std::string stem[NUM_STEMS];
	static std::string wavPath();
	/** The names; the stems saved for exactly this loop (compared with `full`, the loop itself). */
	void read(const Audio& full);
};

} // namespace mosaik
