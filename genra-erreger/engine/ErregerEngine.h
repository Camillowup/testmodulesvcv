// SPDX-License-Identifier: GPL-3.0-only
// The plain C interface between the Rack plugin (built with MinGW) and the synth engine (a library of its own, built
// with MSVC on Windows): the emulation of Gearmulator (GPL-3.0, The Usual Suspects). No C++ types cross it.
#pragma once
#include <stddef.h>
#include <stdint.h>

#ifdef _WIN32
#define ER_CALL __cdecl
#else
#define ER_CALL
#endif

#define ER_API_VERSION 1
#define ER_BLOCK 64    // frames per block
#define ER_PRESET 512  // bytes of a Single (TI)
#define ER_OUTS 6      // OUT 1 L/R, 2 L/R, 3 L/R

typedef struct ErMidi {
	uint8_t a, b, c;
	uint8_t offset; // frame in the block
} ErMidi;

typedef struct ErTransport {
	float bpm;
	int playing;
	double ppq;
} ErTransport;

typedef struct ErApi {
	int version;
	/** Boots the firmware (seconds; not for the audio or UI thread). nullptr: the text of the error in err. */
	void* (ER_CALL* create)(const uint8_t* rom, size_t size, float sampleRate, char* err, int errLen);
	void (ER_CALL* destroy)(void* e);
	/** Audio thread: hand over one block of ER_BLOCK frames, get an earlier one (latency: `latency` blocks). in: 2, out:
	 *  ER_OUTS pointers. Never waits. False: the engine was late, the block is silent. */
	int (ER_CALL* block)(void* e, const float* const* in, float* const* out, const ErMidi* midi, int numMidi,
	                     const ErTransport* transport);
	/** Any one thread besides the audio thread: a whole Single into the edit buffer. */
	void (ER_CALL* setPreset)(void* e, const uint8_t* data);
	/** The edit buffer as the firmware has it after setPreset (older sounds are upgraded to the TI's format). Returns a
	 *  counter that goes up with each one that came in (0: none yet). */
	int (ER_CALL* getPreset)(void* e, uint8_t* data);
	/** Audio thread: one byte of the edit buffer (0..511). */
	void (ER_CALL* setByte)(void* e, int index, int value);
	void (ER_CALL* setLatency)(void* e, int blocks);
	/** The share of real time the engine needs (0..1+), and how many blocks came late. */
	float (ER_CALL* load)(void* e);
	int (ER_CALL* late)(void* e);
	/** The factory Singles in the firmware. */
	int (ER_CALL* romPresets)(void* e);
	int (ER_CALL* romPreset)(void* e, int i, uint8_t* data);
	/** The Singles in a .mid / .syx bank file; cb for each. Returns how many. */
	int (ER_CALL* parseBank)(const uint8_t* data, size_t size, void (ER_CALL* cb)(void* user, const uint8_t* data), void* user);
} ErApi;

typedef const ErApi* (ER_CALL* ErGetApi)(void);
