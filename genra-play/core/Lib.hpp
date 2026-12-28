// SPDX-License-Identifier: GPL-3.0-only
// GENRA PLAY: the card. The Polyend Play's own card as it is (Samples, Sample Packs, Artist Samples …): every WAV is
// found and sorted by its name and its folders into the kit's voices, breaks and loops. MUSIC and LOOPS are KISTE's.
#pragma once
#include "Dsp.hpp"
#include "plat.h"

namespace gp {
enum Kind { KD_VOICE0, KD_BREAK = 8, KD_KISTE, KD_NONE, NUM_KINDS };
struct File {
	uint32_t cluster, size;
	uint16_t dir;
	uint8_t kind;
	char shrt[13];
	char name[24];
};
struct Dir {
	uint32_t cluster;
	int16_t up;      // its parent, -1: the root
	uint8_t depth, flags; // flags: 1 music / loops, 2 breaks, 4 system (left out)
	int8_t voice;    // what its name says, -1: nothing
	char shrt[13];
	char name[24];
	uint16_t kiste;  // KISTE files in it
};
struct Lib {
	static const int FILES = 12000, DIRS = 700, FOLDERS = 15;
	File f[FILES];
	Dir d[DIRS];
	int nf, nd, scan; // scan: the next folder to read, -1: done
	uint16_t of[NUM_KINDS][FILES / 2];
	int n[NUM_KINDS];
	uint16_t folder[FOLDERS]; // KISTE's folders
	int nFolders;
	static const int KITS = 120;
	uint16_t kit[KITS];       // folders with a kick, a snare and a hat in them (or right below)
	int nKits;
	uint16_t saves;           // GENRA01.GPL .. 16
	void begin();
	bool step();      // one folder; true while there is more
	bool done() const { return scan < 0; }
	/** "/SAMPLE~1/KICKS/BD01.WAV" */
	void path(int file, char* out, int cap) const;
	int find(const char* path) const;
	bool below(int dir, int top) const;
private:
	void finish();
	static void add(void* ctx, const char* l, const char* s, int dir, uint32_t cl, uint32_t size);
	int at;
};
/** What a name says: a voice of the kit, KD_BREAK, KD_KISTE, or -1. */
int kindOfName(const char* name);

// ------------------------------------------------------------------------------------------------ a WAV
struct Wav {
	uint32_t rate, frames, data; // data: where it starts
	int ch, bits;
	bool flt;
};
bool wavHead(uint32_t cluster, uint32_t size, Wav& w);
/** Read on (after pl_seek): up to `n` frames as int16, mono or stereo. Returns the frames. */
int wavRead(const Wav& w, int16_t* out, int n, int ch);

// ------------------------------------------------------------------------------------------------ what a loop is
struct Tempo {
	float bpm = 0.f;      // 0: none found
	uint32_t start = 0;   // the first downbeat (a guess), frames
	uint32_t len = 0;     // `bars` bars, frames
	int bars = 2;
};
/** A whole loop: its bars from its length (and a number in its name). */
Tempo tempoOfLoop(uint32_t frames, float rate, const char* name);
/** A place in a song: tempo by autocorrelation, the start on a strong beat. `work`: 7600 floats. */
Tempo tempoOfSong(const int16_t* d, uint32_t frames, int ch, float rate, int bars, float* work);
/** 0..11 major, 12..23 minor (as hh: root + 12 * minor), -1. */
int keyOf(const int16_t* d, uint32_t frames, int ch, float rate);
/** Each 16th: 1 kick 2 snare 4 hat, 0 nothing. */
void kindsOf(const Loop& l, uint8_t kinds[64]);
} // namespace gp
