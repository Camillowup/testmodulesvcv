// SPDX-License-Identifier: GPL-3.0-only
// MOSAIK's engine, plain C++ without Rack (test/engine_test.cpp): a sample is cut into slices, each slice gets its
// pitch, the slices lie on the keys. Analysis (worker thread) -> Keys (worker thread) -> Player (audio thread).
#pragma once
#include <atomic>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace mosaik {

struct Audio {
	std::vector<float> L, R; // same length
	float sr = 48000.f;
	size_t frames() const { return L.size(); }
};

/** What does not change with SLICE: the frames' pitch, loudness and how new they sound. */
struct Analysis {
	std::shared_ptr<const Audio> audio;
	std::vector<int64_t> joints;                 // where one file ends and the next begins (a cut is always there)
	double hop = 0;                              // audio samples per frame
	std::vector<float> midi, ap, rms, flux;      // pitch (-1 none), aperiodicity 0..1, loudness, onset strength
	std::vector<float> low;                      // the signal at about 22 kHz, mono (for chords)
	double lowRate = 0;
	float peakRms = 0;
};

struct Slice {
	int64_t a = 0, b = 0;    // samples
	float pitch = -1.f;      // MIDI, with cents; -1: no clear note (left out)
	float held = -1.f;       // … of the part that repeats (vibrato: its middle)
	int note = -1;
	float q = 0.f;           // how clear the note is
	float gain = 1.f;        // evens out quiet and loud slices
	int64_t la = 0, lb = 0;  // HOLD: the part that repeats
	int xf = 0;              // … and its crossfade (samples)
	bool alike = true;       // both ends of the crossfade are in phase
};

static const int COLUMNS = 300;

struct Keys {
	std::shared_ptr<const Analysis> an;
	std::vector<Slice> slices;       // in the order of the sample
	std::vector<int> key[128];       // slices of a note, the clearest first
	int used = 0;                    // slices with a note
	int keysUsed = 0, lo = 60, hi = 60;
	int tonic = -1;                  // 0..11 major, 12..23 minor, -1 unknown
	std::string name;
	int files = 1;
	float colPeak[COLUMNS] = {};     // the picture of the sample
	int colSlice[COLUMNS] = {};
};

/** nullptr if cancelled. */
std::shared_ptr<Analysis> analyse(std::shared_ptr<const Audio> audio, const std::vector<int64_t>& joints,
                                  const std::atomic<bool>* cancel = nullptr, std::atomic<float>* progress = nullptr);
/** fine: 0 long slices … 1 short ones. */
std::shared_ptr<Keys> cut(std::shared_ptr<const Analysis> an, float fine, const std::atomic<bool>* cancel = nullptr);
/** Audio of several files, one after the other (all at the first one's rate). */
void append(Audio& to, const Audio& from);
std::string keyName(int tonic);
const char* noteName(int note);

/** Which slice plays a note, and how far it is retuned. */
struct Choice {
	int slice = -1;
	float target = 60.f; // the note that sounds (another one if the wanted one is out of reach)
	bool borrowed = false; // retuned from a neighbouring key
	bool moved = false;    // another note than asked for
};
struct Picker {
	uint8_t turn[128] = {};
	/** note: as played (with cents). variety 0..1, reach in semitones 0..12, chord: pitch classes (bits), 0 none. */
	Choice pick(const Keys& k, float note, float variety, int reach, int chord);
};

struct Controls {
	bool poly = true, hold = true;
	float a = 0.002f, d = 0.5f, s = 0.8f, r = 0.15f; // seconds; sustain 0..1
	bool noDecay = false; // SHOT with DECAY fully up: the slice as it is
	float variety = 0.4f;
	int reach = 4;
	int octave = 0;
	float tune = 0.f; // semitones
	int chord = 0;
};

class Player {
public:
	static const int VOICES = 8, SLOTS = 20;
	void setRate(float sr) { rate = sr; }
	/** A new set of keys (audio thread; the old one is let go by whoever else holds it). */
	void setKeys(const std::shared_ptr<const Keys>& k);
	const std::shared_ptr<const Keys>& keysNow() const { return keys; }
	void on(int src, float note, float vel, const Controls& c);
	void off(int src);
	/** One slice as it is (a click on the picture). */
	void onSlice(int src, int slice, float vel, const Controls& c);
	void process(const Controls& c, float& l, float& r);
	void killAll();
	/** For the display. */
	struct Shown {
		int note = -1, slice = -1;
	};
	int shown(Shown* out, int max) const;
	int sounding() const;
	bool idle() const;

private:
	struct Voice {
		std::shared_ptr<const Keys> k;
		int slice = -1, src = -1, note = -1;
		double pos = 0;
		float target = 60.f, step = 1.f;
		int stage = 0; // 0 free, 1 attack, 2 decay / sustain, 3 release
		float env = 0.f, vel = 1.f, kill = 1.f;
		bool dying = false, gate = false, hold = true;
		uint64_t age = 0;
	};
	Voice v[SLOTS];
	std::shared_ptr<const Keys> keys;
	Picker picker;
	float rate = 48000.f;
	uint64_t clock = 0;
	void start(int src, int slice, float target, int note, float vel, const Controls& c);
	static void read(const Audio& a, double pos, float& l, float& r);
};

} // namespace mosaik
