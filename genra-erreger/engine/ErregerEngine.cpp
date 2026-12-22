// SPDX-License-Identifier: GPL-3.0-only
// ERREGER's engine: Gearmulator's Virus TI device (GPL-3.0, The Usual Suspects, github.com/dsp56300/gearmulator) behind
// a plain C interface. The device runs on a thread of its own; the audio thread only swaps finished blocks.
#include "ErregerEngine.h"

#include "virusLib/device.h"
#include "synthLib/midiToSysex.h"
#include "synthLib/plugin.h"

#include "dsp56kBase/logging.h"

#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#define ER_EXPORT extern "C" __declspec(dllexport)
#else
#define ER_EXPORT extern "C" __attribute__((visibility("default")))
#endif

using synthLib::MidiEventSource;
using synthLib::SMidiEvent;
using TPreset = virusLib::ROMFile::TPreset;

namespace {

constexpr int QUEUE = 256; // blocks, a power of two
constexpr int MAX_MIDI = 128;
constexpr int BYTES = 1024; // parameter changes on their way

struct Job {
	float in[2][ER_BLOCK];
	float out[ER_OUTS][ER_BLOCK];
	ErMidi midi[MAX_MIDI];
	int numMidi = 0;
	ErTransport transport{120.f, 0, 0.0};
};

struct Engine {
	std::unique_ptr<virusLib::Device> device;
	std::unique_ptr<synthLib::Plugin> plugin;
	std::unique_ptr<virusLib::ROMFile> rom;
	float sampleRate = 48000.f;

	std::array<Job, QUEUE> jobs;
	std::atomic<uint32_t> written{0}, done{0};
	uint32_t readAt = 0; // audio thread
	bool started = false;
	std::atomic<int> latency{2};
	std::atomic<int> lateCount{0};
	std::atomic<float> loadShare{0.f};

	std::array<std::atomic<uint32_t>, BYTES> bytes{};
	std::atomic<uint32_t> bytesW{0}, bytesR{0};

	std::mutex presetLock;
	bool presetNew = false;
	std::array<uint8_t, ER_PRESET> current{};
	int currentSeq = 0;
	std::array<uint8_t, ER_PRESET> preset{};

	std::mutex wakeLock;
	std::condition_variable wake;
	std::atomic<bool> quit{false};
	std::thread worker;

	~Engine() {
		quit = true;
		wake.notify_all();
		if (worker.joinable())
			worker.join();
		plugin.reset();
		device.reset();
	}

	void sendPreset(const uint8_t* data) {
		TPreset p;
		std::memcpy(p.data(), data, ER_PRESET);
		SMidiEvent ev(MidiEventSource::Host);
		ev.sysex = virusLib::Microcontroller::createSingleDump(*rom, virusLib::BankNumber::EditBuffer, virusLib::SINGLE, p);
		plugin->addMidiEvent(ev);
		// and back, once the firmware has taken it
		SMidiEvent rq(MidiEventSource::Host);
		rq.sysex = {0xf0, 0x00, 0x20, 0x33, 0x01, virusLib::OMNI_DEVICE_ID, virusLib::REQUEST_SINGLE, 0x00, virusLib::SINGLE, 0xf7};
		plugin->addMidiEvent(rq);
	}

	void sendByte(int index, int value) {
		static const uint8_t PAGES[4] = {virusLib::PAGE_A, virusLib::PAGE_B, virusLib::PAGE_6E, virusLib::PAGE_6F};
		SMidiEvent ev(MidiEventSource::Host);
		ev.sysex = {0xf0, 0x00, 0x20, 0x33, 0x01, virusLib::OMNI_DEVICE_ID, PAGES[(index >> 7) & 3], virusLib::SINGLE,
		            (uint8_t) (index & 127), (uint8_t) (value & 127), 0xf7};
		plugin->addMidiEvent(ev);
	}

	void render(Job& j) {
		{
			std::unique_lock<std::mutex> l(presetLock, std::try_to_lock);
			if (l.owns_lock() && presetNew) {
				presetNew = false;
				sendPreset(preset.data());
			}
		}
		uint32_t r = bytesR.load(std::memory_order_relaxed);
		const uint32_t w = bytesW.load(std::memory_order_acquire);
		for (; r != w; r++) {
			const uint32_t v = bytes[r % BYTES].load(std::memory_order_relaxed);
			sendByte((int) (v >> 8), (int) (v & 0xff));
		}
		bytesR.store(r, std::memory_order_release);
		for (int i = 0; i < j.numMidi; i++) {
			const ErMidi& m = j.midi[i];
			plugin->addMidiEvent(SMidiEvent(MidiEventSource::Host, m.a, m.b, m.c, m.offset));
		}
		synthLib::TAudioInputs in{};
		synthLib::TAudioOutputs out{};
		in[0] = j.in[0];
		in[1] = j.in[1];
		for (int i = 0; i < ER_OUTS; i++)
			out[i] = j.out[i];
		plugin->process(in, out, ER_BLOCK, j.transport.bpm, j.transport.ppq, j.transport.playing != 0, j.transport.playing != 0);
		midiOut.clear();
		plugin->getMidiOut(midiOut);
		for (const SMidiEvent& ev : midiOut) {
			if (ev.sysex.size() < 524 || ev.sysex[6] != virusLib::DUMP_SINGLE || ev.sysex[7] != 0 || ev.sysex[8] != virusLib::SINGLE)
				continue;
			std::lock_guard<std::mutex> l(presetLock);
			if (presetNew)
				continue; // of the sound before
			std::memcpy(current.data(), ev.sysex.data() + 9, 256);
			std::memcpy(current.data() + 256, ev.sysex.data() + 9 + 257, 256);
			currentSeq++;
		}
		if (plugin->hasPendingDeviceSamplerate())
			plugin->applyPendingDeviceSamplerate();
	}
	std::vector<SMidiEvent> midiOut;

	void run() {
#ifdef _WIN32
		SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
#endif
		const double budget = ER_BLOCK / (double) sampleRate;
		while (!quit) {
			const uint32_t d = done.load(std::memory_order_relaxed);
			if (d == written.load(std::memory_order_acquire)) {
				std::unique_lock<std::mutex> l(wakeLock);
				wake.wait_for(l, std::chrono::milliseconds(5), [&] {
					return quit || done.load(std::memory_order_relaxed) != written.load(std::memory_order_acquire);
				});
				continue;
			}
			const auto t0 = std::chrono::steady_clock::now();
			render(jobs[d % QUEUE]);
			const double dt = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
			loadShare = loadShare + 0.02f * ((float) (dt / budget) - loadShare);
			done.store(d + 1, std::memory_order_release);
		}
	}

	bool block(const float* const* in, float* const* out, const ErMidi* midi, int n, const ErTransport* t) {
		const uint32_t w = written.load(std::memory_order_relaxed);
		const uint32_t lat = (uint32_t) latency.load(std::memory_order_relaxed);
		bool full = w - done.load(std::memory_order_acquire) >= QUEUE - 1 || w - readAt >= QUEUE - 1;
		if (!full) {
			Job& j = jobs[w % QUEUE];
			std::memcpy(j.in[0], in[0], sizeof(j.in[0]));
			std::memcpy(j.in[1], in[1], sizeof(j.in[1]));
			// what did not fit into the last block (the engine was behind) goes first
			j.numMidi = 0;
			for (int i = 0; i < numHeld && j.numMidi < MAX_MIDI; i++) {
				j.midi[j.numMidi] = held[i];
				j.midi[j.numMidi++].offset = 0;
			}
			numHeld = 0;
			for (int i = 0; i < n && j.numMidi < MAX_MIDI; i++)
				j.midi[j.numMidi++] = midi[i];
			j.transport = *t;
			written.store(w + 1, std::memory_order_release);
			wake.notify_one();
		}
		else {
			for (int i = 0; i < n && numHeld < MAX_MIDI; i++)
				held[numHeld++] = midi[i];
		}
		const uint32_t now = written.load(std::memory_order_relaxed);
		// the block that is `lat` blocks old
		if (now - readAt <= lat) {
			silence(out);
			return true; // filling up
		}
		if (now - readAt > lat + 1 && done.load(std::memory_order_acquire) - readAt > 1)
			readAt++; // too far behind after a late phase, or the latency was turned down: catch up
		if (done.load(std::memory_order_acquire) == readAt) {
			silence(out);
			lateCount++;
			return false;
		}
		const Job& j = jobs[readAt % QUEUE];
		for (int i = 0; i < ER_OUTS; i++)
			std::memcpy(out[i], j.out[i], sizeof(j.out[i]));
		readAt++;
		return true;
	}
	ErMidi held[MAX_MIDI];
	int numHeld = 0;

	static void silence(float* const* out) {
		for (int i = 0; i < ER_OUTS; i++)
			std::memset(out[i], 0, sizeof(float) * ER_BLOCK);
	}
};

void putErr(char* err, int len, const char* s) {
	if (err && len > 0) {
		std::strncpy(err, s, (size_t) len - 1);
		err[len - 1] = 0;
	}
}

void* ER_CALL create(const uint8_t* data, size_t size, float sampleRate, char* err, int errLen) {
	Logging::setLogFunc([](const std::string&) {});
	try {
		const std::vector<uint8_t> rom(data, data + size);
		for (const auto model : {virusLib::DeviceModel::TI2, virusLib::DeviceModel::TI}) {
			auto e = std::make_unique<Engine>();
			e->rom = std::make_unique<virusLib::ROMFile>(rom, "firmware.bin", model);
			if (!e->rom->isValid())
				continue;
			synthLib::DeviceCreateParams p;
			p.romData = rom;
			p.romName = "firmware.bin";
			p.hostSamplerate = sampleRate;
			p.customData = (uint32_t) model;
			e->device = std::make_unique<virusLib::Device>(p);
			if (!e->device->isValid())
				continue;
			e->sampleRate = sampleRate;
			e->plugin = std::make_unique<synthLib::Plugin>(e->device.get(), [](synthLib::Device*) {});
			e->plugin->setHostSamplerate(sampleRate, 0.f);
			e->plugin->setBlockSize(ER_BLOCK);
			e->plugin->setLatencyBlocks(0);
			Engine* raw = e.release();
			raw->worker = std::thread([raw] { raw->run(); });
			return raw;
		}
		putErr(err, errLen, "not a Virus TI firmware");
	}
	catch (const std::exception& x) {
		putErr(err, errLen, x.what());
	}
	catch (...) {
		putErr(err, errLen, "the engine could not start");
	}
	return nullptr;
}

void ER_CALL destroy(void* e) { delete static_cast<Engine*>(e); }

int ER_CALL block(void* e, const float* const* in, float* const* out, const ErMidi* midi, int n, const ErTransport* t) {
	return static_cast<Engine*>(e)->block(in, out, midi, n, t) ? 1 : 0;
}

void ER_CALL setPreset(void* h, const uint8_t* data) {
	Engine* e = static_cast<Engine*>(h);
	std::lock_guard<std::mutex> l(e->presetLock);
	std::memcpy(e->preset.data(), data, ER_PRESET);
	e->presetNew = true;
}

int ER_CALL getPreset(void* h, uint8_t* data) {
	Engine* e = static_cast<Engine*>(h);
	std::lock_guard<std::mutex> l(e->presetLock);
	std::memcpy(data, e->current.data(), ER_PRESET);
	return e->currentSeq;
}

void ER_CALL setByte(void* h, int index, int value) {
	Engine* e = static_cast<Engine*>(h);
	const uint32_t w = e->bytesW.load(std::memory_order_relaxed);
	if (index < 0 || index >= ER_PRESET || w - e->bytesR.load(std::memory_order_acquire) >= BYTES)
		return;
	e->bytes[w % BYTES].store(((uint32_t) index << 8) | (uint32_t) (value & 127), std::memory_order_relaxed);
	e->bytesW.store(w + 1, std::memory_order_release);
}

void ER_CALL setLatency(void* e, int blocks) { static_cast<Engine*>(e)->latency = blocks < 1 ? 1 : (blocks > 200 ? 200 : blocks); }
float ER_CALL load(void* e) { return static_cast<Engine*>(e)->loadShare; }
int ER_CALL late(void* e) { return static_cast<Engine*>(e)->lateCount; }

int ER_CALL romPresets(void* e) { return (int) static_cast<Engine*>(e)->rom->getNumSingleBanks() * 128; }
int ER_CALL romPreset(void* e, int i, uint8_t* data) {
	TPreset p;
	if (!static_cast<Engine*>(e)->rom->getSingle(i / 128, i % 128, p))
		return 0;
	std::memcpy(data, p.data(), ER_PRESET);
	return 1;
}

int ER_CALL parseBank(const uint8_t* data, size_t size, void (ER_CALL* cb)(void*, const uint8_t*), void* user) {
	int n = 0;
	try {
		synthLib::SysexBufferList list;
		synthLib::MidiToSysex::extractSysexFromData(list, synthLib::SysexBuffer(data, data + size));
		for (const auto& s : list) {
			// F0 00 20 33 01 id 10 bank program, 256 bytes, checksum [, 256 bytes, checksum], F7
			if (s.size() < 267 || s[1] != 0x00 || s[2] != 0x20 || s[3] != 0x33 || s[6] != virusLib::DUMP_SINGLE)
				continue;
			uint8_t p[ER_PRESET] = {};
			std::memcpy(p, s.data() + 9, 256);
			if (s.size() >= 524)
				std::memcpy(p + 256, s.data() + 9 + 257, 256);
			cb(user, p);
			n++;
		}
	}
	catch (...) {
	}
	return n;
}

const ErApi API = {ER_API_VERSION, create, destroy, block, setPreset, getPreset, setByte, setLatency, load, late, romPresets, romPreset, parseBank};

} // namespace

ER_EXPORT const ErApi* ER_CALL erregerApi(void) { return &API; }
