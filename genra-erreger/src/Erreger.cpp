// SPDX-License-Identifier: GPL-3.0-only
// ERREGER – a virtual analog synth that runs the user's own Virus TI firmware (Gearmulator's emulation, a library of its
// own: engine/). GENRA Test, 22 Dec 2026. One sound per module. Follows GENRA CHOP without cables (right-click › Follow);
// every knob, field, key and the preset lists are Rack parameters, so MIDI-MAP learns them all.
// Panel: tools/erreger_panel.py. Firmware and sounds: Library.hpp (never part of the plugin).
#include "plugin.hpp"
#include "../genra/Follow.hpp"
#include "../genra/OutLimit.hpp"
#include "../genra/ui/GenraUI.hpp"
#include "../genra/ui/PresetSelect.hpp"
#include "EngineLib.hpp"
#include "ErregerLayout.hpp"
#include "ErregerParams.hpp"
#include "Library.hpp"
#include <functional>
#include <osdialog.h>

namespace erreger {

namespace L = erlay;
namespace gui = genra_ui;

static const NVGcolor CREAM = nvgRGB(0xec, 0xe7, 0xda), SOFT = nvgRGB(0xb9, 0xb4, 0xa6), CYAN = nvgRGB(0x4f, 0xc3, 0xd0),
                      TEAL = nvgRGB(0x1f, 0x7f, 0x8c), KEYOFF = nvgRGB(0x2a, 0x29, 0x28), WHITE = nvgRGB(0xff, 0xff, 0xff);
static const int SCOPE = 160;
static const char* const PAGES[4] = {"SOUND", "MATRIX", "ARP", "SETUP"};
static const int NOTE_NONE = -1;

struct Erreger : Module, follow::Host {
	enum InputId {
		IN_VOCT, IN_GATE, IN_VEL, IN_ACC, IN_SLIDE, IN_MOD, IN_CLOCK, IN_RESET, IN_BEND, CV_CUT1, CV_CUT2, CV_RES, CV_WAVE1,
		CV_WAVE2, CV_BAL, CV_FM, IN_L, IN_R, NUM_INPUTS
	};
	enum OutputId { OUT_L, OUT_R, NUM_OUTPUTS };

	struct ByteQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			return valueText(DEFS[paramId], (int) std::round(getValue()));
		}
		void setDisplayValueString(std::string s) override {
			const ParamDef& d = DEFS[paramId];
			if (d.list) {
				std::string want = string::uppercase(s);
				for (int i = 0; i < d.list->n; i++)
					if (want == d.list->names[i])
						setValue((float) (d.list->values ? d.list->values[i] : i));
				return;
			}
			setValue((float) (std::atoi(s.c_str()) + d.mid));
		}
	};
	struct CatQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			Erreger* m = dynamic_cast<Erreger*>(module);
			return m ? m->catName() : "";
		}
	};

	// ---------------------------------------------------------------- the engine
	const ErApi* api = nullptr;
	std::atomic<void*> eng{nullptr};   // in use (audio thread)
	std::atomic<void*> booted{nullptr}; // ready, not taken over yet
	std::atomic<bool> booting{false};
	std::thread boot;
	std::mutex errLock;
	std::string bootError;
	int bootedVersion = -1; // the library's version of the last try

	// ---------------------------------------------------------------- the sound
	std::mutex soundLock;             // the UI changes the sound, the audio thread only tries it
	uint8_t edit[SINGLE_BYTES] = {};  // the whole sound, also what has no knob
	int sent[SINGLE_BYTES];           // what the engine has (with CV)
	int seen[NUM_SOUND_PARAMS];       // the knobs as of the last look
	bool hasSound = false, sendAll = false;
	int adopted = 0;                  // the engine's counter of sounds that came back
	bool wantBack = false;            // the sound that comes back (upgraded) sets the knobs
	int reverbMode = 1;
	std::string soundName, soundCat;
	int soundIndex = -1;              // in its category
	uint32_t selCode = 0;             // PresetSelect: values the code sets do not load

	// ---------------------------------------------------------------- notes, clock, audio
	struct Voice {
		bool gate = false;
		int note = NOTE_NONE;
	};
	Voice voice[16];
	int noteUse[128] = {};
	int heldVoices = 0;
	ErMidi midi[96];
	int numMidi = 0;
	int bendSent = 8192, modSent = 0, ctl = 0;
	bool glide = false;
	dsp::SchmittTrigger clockTrig, resetTrig;
	int ppqn = 4;
	float sinceClock = 0.f, bpm = 120.f;
	bool clockSeen = false;
	double ppq = 0.0, clockPpq = 0.0;
	float inBuf[2][ER_BLOCK] = {}, outBuf[ER_OUTS][ER_BLOCK] = {};
	int pos = 0;
	float scope[SCOPE] = {}, shown[SCOPE] = {};
	int scopeAt = 0, scopeDiv = 0;
	std::atomic<float> loadShown{0.f};
	std::atomic<int> lateShown{0}, latency{2};

	Erreger() {
		config(NUM_ALL_PARAMS, NUM_INPUTS, NUM_OUTPUTS, 0);
		for (int i = 0; i < NUM_SOUND_PARAMS; i++) {
			const ParamDef& d = DEFS[i];
			configParam<ByteQuantity>(i, (float) d.lo, (float) d.hi, (float) d.def, d.name);
			paramQuantities[i]->snapEnabled = d.list || d.hi - d.lo <= 15;
			seen[i] = d.def;
		}
		// matrix and setup are nothing for "Randomize"
		for (int i : {P_VOLUME, P_BENDUP, P_INMODE, P_INSEL, P_KEYMODE, P_ARPMODE, P_ARPHOLD, P_PAN})
			paramQuantities[i]->randomizeEnabled = false;
		static const char* const FXN[6] = {"Distortion", "Character", "Chorus", "Phaser", "Delay", "Reverb"};
		for (int i = 0; i < 6; i++) {
			configSwitch(P_DISTON + i, 0.f, 1.f, 0.f, FXN[i], {"Off", "On"});
			paramQuantities[P_DISTON + i]->randomizeEnabled = false;
		}
		configSwitch(P_PAGE, 0.f, 3.f, 0.f, "Display page", {"Sound", "Matrix", "Arp", "Setup"});
		configParam<CatQuantity>(P_CAT, 0.f, 63.f, 0.f, "Sound category");
		paramQuantities[P_CAT]->snapEnabled = true;
		genra_presel::config(this, P_PRESETSEL);
		configParam(P_LATENCY, 1.f, 12.f, 1.f, "Buffer beyond the audio device's block (more: safer, later)", " x 64 samples");
		paramQuantities[P_LATENCY]->snapEnabled = true;
		for (int i : {P_PAGE, P_CAT, P_LATENCY})
			paramQuantities[i]->randomizeEnabled = paramQuantities[i]->resetEnabled = false;

		configInput(IN_VOCT, "V/Oct (polyphonic, semitones)");
		configInput(IN_GATE, "Gate (polyphonic)");
		configInput(IN_VEL, "Velocity (0–10 V)");
		configInput(IN_ACC, "Accent (gate: louder)");
		configInput(IN_SLIDE, "Slide (gate: glide into the next note)");
		configInput(IN_MOD, "Mod wheel (0–10 V)");
		configInput(IN_CLOCK, "Clock (arpeggiator, LFOs and delay in time; GENRA: 16ths)");
		configInput(IN_RESET, "Reset (back to the first beat)");
		configInput(IN_BEND, "Pitch bend (±5 V)");
		configInput(CV_CUT1, "Cutoff 1 CV");
		configInput(CV_CUT2, "Cutoff 2 CV");
		configInput(CV_RES, "Resonance CV (both filters)");
		configInput(CV_WAVE1, "Osc 1 shape CV (wavetable: index)");
		configInput(CV_WAVE2, "Osc 2 shape CV (wavetable: index)");
		configInput(CV_BAL, "Balance oscillator 1 / 2 CV");
		configInput(CV_FM, "FM amount CV");
		configInput(IN_L, "External audio left (SETUP page: INPUT)");
		configInput(IN_R, "External audio right (normalled to left)");
		configOutput(OUT_L, "Left (alone: mono)");
		configOutput(OUT_R, "Right");

		srcName = "ERREGER";
		audioL = OUT_L;
		audioR = OUT_R;
		fol.bind(IN_VOCT, follow::VOCT);
		fol.bind(IN_GATE, follow::GATE);
		fol.bind(IN_VEL, follow::VEL);
		fol.bind(IN_ACC, follow::ACC);
		fol.bind(IN_SLIDE, follow::SLIDE);
		fol.bind(IN_MOD, follow::MOD);
		fol.bind(IN_CLOCK, follow::CLOCK);
		fol.bind(IN_RESET, follow::RESET);
		for (int& s : sent)
			s = -1;
	}
	~Erreger() {
		if (boot.joinable())
			boot.join();
		dropEngine();
	}
	void dropEngine() { // no process() may run
		if (void* e = eng.exchange(nullptr))
			api->destroy(e);
		if (void* e = booted.exchange(nullptr))
			api->destroy(e);
	}

	// ---------------------------------------------------------------- booting (UI thread; the work on a thread)
	void bootStep() {
		Library& lib = Library::get();
		lib.start();
		if (booting || eng || booted)
			return;
		int v = lib.version;
		if (v == bootedVersion || lib.state != Library::READY)
			return;
		std::shared_ptr<const std::vector<uint8_t>> rom = lib.firmware();
		bootedVersion = v;
		if (!rom)
			return;
		std::string why;
		api = engineApi(&why);
		if (!api) {
			std::lock_guard<std::mutex> l(errLock);
			bootError = why;
			return;
		}
		if (boot.joinable())
			boot.join();
		booting = true;
		float sr = APP->engine->getSampleRate();
		boot = std::thread([this, rom, sr]() {
			char err[160] = "";
			void* e = api->create(rom->data(), rom->size(), sr, err, sizeof(err));
			{
				std::lock_guard<std::mutex> l(errLock);
				bootError = e ? "" : err;
			}
			if (e)
				Library::get().useFactory(e);
			booted = e;
			booting = false;
		});
	}
	void onSampleRateChange(const SampleRateChangeEvent& e) override {
		// the engine lock is held: nothing runs. The engine starts again at the new rate.
		if (boot.joinable())
			boot.join();
		if (api)
			dropEngine();
		std::memset(outBuf, 0, sizeof(outBuf));
		bootedVersion = -1;
	}
	void onRemove(const RemoveEvent& e) override { follow::gone(this); }
	void onPortChange(const PortChangeEvent& e) override { fol.portChange(e); }

	std::string statusText() {
		if (eng || booted)
			return "OK";
		if (booting)
			return "BOOTING";
		Library& lib = Library::get();
		if (lib.state == Library::COPYING)
			return "COPYING";
		if (lib.state != Library::READY)
			return "SEARCHING";
		return lib.firmware() ? "ERROR" : "NO ROM";
	}
	std::string messageText() {
		Library& lib = Library::get();
		if (lib.state == Library::COPYING)
			return string::f("COPYING YOUR SOUNDS: %d", (int) lib.copied);
		{
			std::lock_guard<std::mutex> l(errLock);
			if (!bootError.empty())
				return string::uppercase(bootError);
		}
		return eng || booted ? "" : string::uppercase(lib.message());
	}

	// ---------------------------------------------------------------- sounds (UI thread)
	int cat() { return (int) std::round(params[P_CAT].getValue()); }
	std::string catName() {
		std::shared_ptr<const SoundSet> s = Library::get().sounds();
		int c = cat();
		return c >= 0 && c < (int) s->cats.size() ? s->cats[c].name : "";
	}
	/** The knobs from the sound (soundLock held). */
	void knobsFromSound(bool patch = false) {
		for (int i = 0; i < NUM_SOUND_PARAMS; i++) {
			const ParamDef& d = DEFS[i];
			int v = edit[d.byte];
			if (i == P_CHO_A && edit[PA + 103] > 1)
				v = edit[d.byte2]; // every chorus but the classic one has a mix of its own
			for (int f = 0; f < 6; f++)
				if (FX_GATE[f] == i) {
					params[P_DISTON + f].setValue(v ? 1.f : 0.f);
					if (!v)
						v = patch ? (int) std::round(params[i].getValue()) : d.def; // what ON brings
				}
			v = clamp(v, d.lo, d.hi);
			params[i].setValue((float) v);
			seen[i] = v;
		}
		reverbMode = edit[REVERB_MODE_BYTE] ? edit[REVERB_MODE_BYTE] : 1;
		params[P_REVON].setValue(edit[REVERB_MODE_BYTE] ? 1.f : 0.f);
	}
	void loadSound(int c, int index) {
		std::shared_ptr<const SoundSet> s = Library::get().sounds();
		if (c < 0 || c >= (int) s->cats.size() || index < 0 || index >= (int) s->cats[c].items.size())
			return;
		const Sound& x = s->sounds[s->cats[c].items[index]];
		std::lock_guard<std::mutex> l(soundLock);
		std::memcpy(edit, x.data(), SINGLE_BYTES);
		hasSound = sendAll = true;
		soundName = presetName(edit);
		soundCat = s->cats[c].name;
		soundIndex = index;
		params[P_CAT].setValue((float) c);
		int n = (int) s->cats[c].items.size();
		params[P_PRESETSEL].setValue(n > 1 ? index / (float) (n - 1) : 0.f);
		selCode++;
		knobsFromSound();
	}
	/** Undo-able, for a click or the wheel. */
	void chooseSound(int c, int index) {
		history::ModuleChange* h = new history::ModuleChange;
		h->name = "load sound";
		h->moduleId = id;
		h->oldModuleJ = toJson();
		loadSound(c, index);
		h->newModuleJ = toJson();
		APP->history->push(h);
	}
	void uiStep() {
		bootStep();
		std::shared_ptr<const SoundSet> s = Library::get().sounds();
		if (!hasSound && eng && !s->cats.empty())
			loadSound(s->cats[0].name == "INIT" && s->cats.size() > 1 ? 1 : 0, 0); // something to hear at once
		void* e = eng;
		if (e && wantBack) {
			uint8_t back[SINGLE_BYTES];
			int n = api->getPreset(e, back);
			std::lock_guard<std::mutex> l(soundLock);
			if (n != adopted && !sendAll && wantBack) {
				adopted = n;
				wantBack = false;
				// a knob turned in the meantime stays
				bool touched = false;
				for (int i = 0; i < NUM_SOUND_PARAMS; i++)
					touched = touched || (int) std::round(params[i].getValue()) != seen[i];
				if (!touched) {
					std::memcpy(edit, back, SINGLE_BYTES);
					for (int i = 0; i < SINGLE_BYTES; i++)
						sent[i] = edit[i];
					knobsFromSound();
				}
			}
		}
	}

	// presets the followed GENRA may switch (NEW): the ones of the category chosen
	int hostPresetCount() override {
		std::shared_ptr<const SoundSet> s = Library::get().sounds();
		int c = cat();
		return c < (int) s->cats.size() ? (int) s->cats[c].items.size() : 0;
	}
	void hostPresetInfo(int i, char* name, int nl, char* style, int sl) override {
		std::shared_ptr<const SoundSet> s = Library::get().sounds();
		int c = cat();
		bool ok = c < (int) s->cats.size() && i >= 0 && i < (int) s->cats[c].items.size();
		follow::putStr(name, nl, ok ? presetName(s->sounds[s->cats[c].items[i]].data()).c_str() : "");
		follow::putStr(style, sl, "");
	}
	int hostPresetCurrent() override { return soundCat == catName() ? soundIndex : -1; }
	void hostPresetLoad(int i) override { loadSound(cat(), i); }

	// ---------------------------------------------------------------- audio
	void push(int a, int b, int c) {
		if (numMidi < (int) (sizeof(midi) / sizeof(midi[0])))
			midi[numMidi++] = {(uint8_t) a, (uint8_t) b, (uint8_t) c, (uint8_t) pos};
	}
	void noteOff(Voice& v) {
		if (v.note == NOTE_NONE)
			return;
		if (--noteUse[v.note] <= 0) {
			noteUse[v.note] = 0;
			push(0x80, v.note, 0);
		}
		v.note = NOTE_NONE;
	}
	void notes() {
		int n = clamp(std::max(inputs[IN_VOCT].getChannels(), inputs[IN_GATE].getChannels()), 0, 16);
		heldVoices = 0;
		for (int c = 0; c < 16; c++) {
			Voice& v = voice[c];
			float g = c < n ? inputs[IN_GATE].getPolyVoltage(c) : 0.f;
			bool on = g >= 1.f || (v.gate && g > 0.1f);
			if (!on) {
				if (v.gate)
					noteOff(v);
				v.gate = false;
				continue;
			}
			heldVoices++;
			float semi = inputs[IN_VOCT].getPolyVoltage(c) * 12.f + 60.f;
			bool moved = v.gate && std::fabs(semi - v.note) > 0.6f; // (a bit past the middle: no flutter)
			if (v.gate && !moved)
				continue;
			int note = clamp((int) std::round(semi), 0, 127);
			float vel = inputs[IN_VEL].isConnected() ? clamp(inputs[IN_VEL].getPolyVoltage(c) * 0.1f, 0.f, 1.f) : 0.75f;
			if (inputs[IN_ACC].getPolyVoltage(c) >= 1.f)
				vel = std::min(1.f, vel + 0.25f);
			glide = inputs[IN_SLIDE].getPolyVoltage(c) >= 1.f;
			void* e = eng;
			if (e)
				sendByte(e, PA + 5, portamento());
			Voice old = v;
			v.gate = true;
			v.note = note;
			noteUse[note]++;
			push(0x90, note, clamp((int) std::round(vel * 126.f) + 1, 1, 127));
			if (old.gate && old.note != NOTE_NONE) // after the new one: a tied note
				noteOff(old);
		}
	}
	int portamento() { return glide ? std::max<int>(edit[PA + 5], 40) : edit[PA + 5]; }
	void sendByte(void* e, int b, int v) {
		if (sent[b] == v)
			return;
		sent[b] = v;
		api->setByte(e, b, v);
	}
	/** Every few blocks: knobs, keys and CV into the engine. */
	void controls(void* e) {
		std::unique_lock<std::mutex> l(soundLock, std::try_to_lock);
		if (!l.owns_lock())
			return;
		if (sendAll) {
			if (!hasSound)
				return;
			sendAll = false;
			wantBack = true;
			api->setPreset(e, edit);
			for (int i = 0; i < SINGLE_BYTES; i++)
				sent[i] = edit[i];
		}
		if (!hasSound)
			return;
		int o1 = (int) std::round(params[P_O1MODE].getValue()), o2 = (int) std::round(params[P_O2MODE].getValue());
		for (int i = 0; i < NUM_SOUND_PARAMS; i++) {
			const ParamDef& d = DEFS[i];
			int v = clamp((int) std::round(params[i].getValue()), d.lo, d.hi);
			if ((i == P_O1WAVE && o1 == 0) || (i == P_O2WAVE && o2 == 0))
				v = std::min(v, 63);
			if (v != seen[i]) {
				seen[i] = v;
				edit[d.byte] = (uint8_t) v;
				if (d.byte2 >= 0)
					edit[d.byte2] = (uint8_t) v;
			}
		}
		for (int f = 0; f < 5; f++) { // an effect that is off: its type or mix is 0 in the sound
			const ParamDef& d = DEFS[FX_GATE[f]];
			int v = params[P_DISTON + f].getValue() > 0.5f ? seen[FX_GATE[f]] : 0;
			edit[d.byte] = (uint8_t) v;
			sendByte(e, d.byte, v);
		}
		edit[REVERB_MODE_BYTE] = params[P_REVON].getValue() > 0.5f ? (uint8_t) reverbMode : 0;
		sendByte(e, REVERB_MODE_BYTE, edit[REVERB_MODE_BYTE]);
		for (int i = 0; i < NUM_SOUND_PARAMS; i++) {
			const ParamDef& d = DEFS[i];
			if (i == P_PORTA) {
				sendByte(e, d.byte, portamento());
				continue;
			}
			int cv = i == P_CUT1 ? CV_CUT1 : i == P_CUT2 ? CV_CUT2 : i == P_RES1 || i == P_RES2 ? CV_RES
			         : i == P_O1SHAPE ? CV_WAVE1 : i == P_O2SHAPE ? CV_WAVE2 : i == P_OSCBAL ? CV_BAL : i == P_O2FM ? CV_FM : -1;
			int v = edit[d.byte];
			if (cv >= 0 && inputs[cv].isConnected())
				v = clamp((int) std::round(v + inputs[cv].getVoltage() * 12.7f), d.lo, d.hi);
			sendByte(e, d.byte, v);
			if (d.byte2 >= 0)
				sendByte(e, d.byte2, edit[d.byte2]);
		}
		int bend = clamp((int) std::round(8192 + inputs[IN_BEND].getVoltage() * (8192 / 5.f)), 0, 16383);
		if (bend != bendSent) {
			bendSent = bend;
			push(0xe0, bend & 127, bend >> 7);
		}
		int mod = clamp((int) std::round(inputs[IN_MOD].getVoltage() * 12.7f), 0, 127);
		if (mod != modSent) {
			modSent = mod;
			push(0xb0, 1, mod);
		}
	}
	void clock(const ProcessArgs& args) {
		sinceClock += args.sampleTime;
		if (resetTrig.process(inputs[IN_RESET].getVoltage(), 0.1f, 1.f)) {
			clockSeen = false;
			sinceClock = 0.f;
			ppq = clockPpq = 0.0;
		}
		bool connected = inputs[IN_CLOCK].isConnected();
		if (clockTrig.process(inputs[IN_CLOCK].getVoltage(), 0.1f, 1.f)) {
			if (clockSeen && sinceClock > 0.005f && sinceClock < 4.f) {
				bpm = clamp(60.f / (sinceClock * ppqn), 20.f, 400.f);
				clockPpq += 1.0 / ppqn;
			}
			// the position follows the clock: small errors softly, big ones at once
			double err = clockPpq - ppq;
			ppq += std::fabs(err) > 0.3 ? err : std::max(0.0, err) * 0.5;
			clockSeen = true;
			sinceClock = 0.f;
		}
		if (!connected)
			clockSeen = false;
		// up to the next pulse, never past it: the position never has to go back
		double step = bpm / 60.0 * args.sampleTime;
		if (!clockSeen || ppq + step < clockPpq + 1.0 / ppqn)
			ppq += step;
	}
	void process(const ProcessArgs& args) override {
		fol.process(this, args.frame); // FOLLOW GENRA: the jacks without a cable
		clock(args);
		void* e = eng;
		if (!e && booted.load()) {
			e = booted.exchange(nullptr);
			numMidi = 0;
			for (Voice& v : voice)
				v = Voice();
			std::memset(noteUse, 0, sizeof(noteUse));
			sendAll = hasSound;
			adopted = 0;
			bendSent = 8192, modSent = 0;
			eng = e;
		}
		if (!e) {
			outputs[OUT_L].setVoltage(0.f);
			outputs[OUT_R].setVoltage(0.f);
			return;
		}
		notes();
		float inL = inputs[IN_L].getVoltageSum();
		inBuf[0][pos] = clamp(inL * 0.1f, -1.f, 1.f);
		inBuf[1][pos] = clamp((inputs[IN_R].isConnected() ? inputs[IN_R].getVoltageSum() : inL) * 0.1f, -1.f, 1.f);
		float l = genra_out::limit(outBuf[0][pos] * 8.f), r = genra_out::limit(outBuf[1][pos] * 8.f);
		// L alone: the mono sum
		outputs[OUT_L].setVoltage(outputs[OUT_R].isConnected() || pulled(args.frame) ? l : 0.5f * (l + r));
		outputs[OUT_R].setVoltage(r);
		if (++scopeDiv >= 8) {
			scopeDiv = 0;
			float s = 0.5f * (l + r);
			// from a rising zero crossing on
			if (scopeAt > 0 || (s >= 0.f && lastScope < 0.f) || ++scopeWait > 400) {
				scopeWait = 0;
				scope[scopeAt++] = s;
				if (scopeAt >= SCOPE) {
					scopeAt = 0;
					std::memcpy(shown, scope, sizeof(shown));
				}
			}
			lastScope = s;
		}
		if (++pos < ER_BLOCK)
			return;
		pos = 0;
		if (++ctl >= 4) {
			ctl = 0;
			controls(e);
			loadShown = api->load(e);
			lateShown = api->late(e);
			// Rack works in bursts of the audio device's block: that much has to be ready, and BUFFER on top
			int burst = clamp(APP->engine->getBlockFrames(), 0, 8192);
			latency = (burst + ER_BLOCK - 1) / ER_BLOCK + (int) std::round(params[P_LATENCY].getValue());
			api->setLatency(e, latency);
		}
		const float* in[2] = {inBuf[0], inBuf[1]};
		float* out[ER_OUTS];
		for (int i = 0; i < ER_OUTS; i++)
			out[i] = outBuf[i];
		ErTransport t = {bpm, 1, ppq};
		api->block(e, in, out, midi, numMidi, &t);
		numMidi = 0;
	}
	float lastScope = 0.f;
	int scopeWait = 0;

	json_t* dataToJson() override {
		json_t* j = json_object();
		std::lock_guard<std::mutex> l(soundLock);
		json_object_set_new(j, "ppqn", json_integer(ppqn));
		if (hasSound) {
			json_object_set_new(j, "sound", json_string(string::toBase64(edit, SINGLE_BYTES).c_str()));
			json_object_set_new(j, "name", json_stringn_nocheck(soundName.c_str(), soundName.size()));
			json_object_set_new(j, "category", json_string(soundCat.c_str()));
			json_object_set_new(j, "index", json_integer(soundIndex));
		}
		fol.toJson(j);
		return j;
	}
	void dataFromJson(json_t* j) override {
		std::lock_guard<std::mutex> l(soundLock);
		selCode++;
		fol.fromJson(j);
		if (json_t* v = json_object_get(j, "ppqn"))
			ppqn = clamp((int) json_integer_value(v), 1, 24);
		json_t* s = json_object_get(j, "sound");
		if (!s || !json_is_string(s))
			return;
		std::vector<uint8_t> b;
		try {
			b = string::fromBase64(json_string_value(s));
		}
		catch (std::exception& e) {
		}
		if (b.size() != (size_t) SINGLE_BYTES)
			return;
		for (int i = 0; i < SINGLE_BYTES; i++)
			edit[i] = b[i] & 127;
		hasSound = sendAll = true;
		if (json_t* v = json_object_get(j, "name"))
			soundName = json_string_value(v) ? json_string_value(v) : "";
		if (json_t* v = json_object_get(j, "category"))
			soundCat = json_string_value(v) ? json_string_value(v) : "";
		if (json_t* v = json_object_get(j, "index"))
			soundIndex = (int) json_integer_value(v);
		reverbMode = edit[REVERB_MODE_BYTE] ? edit[REVERB_MODE_BYTE] : 1;
		knobsFromSound(true); // an effect that is off keeps the type and mix saved with the patch
	}
};

// ------------------------------------------------------------------------------------------------ widgets
static Vec P(const float* p) { return mm2px(Vec(p[0], p[1])); }
static void place(Widget* w, const float* f) {
	w->box.pos = mm2px(Vec(f[0], f[1]));
	w->box.size = mm2px(Vec(f[2], f[3]));
}

/** Text in a given width: smaller if it has to be (not below 1.7 mm, then cut). */
static void fitText(NVGcontext* vg, float x, float y, float w, const std::string& t, float size, NVGcolor c) {
	auto f = gui::boldFont();
	if (!f || f->handle < 0)
		return;
	nvgFontFaceId(vg, f->handle);
	nvgFontSize(vg, size);
	nvgTextLetterSpacing(vg, 0.25f);
	float need = nvgTextBounds(vg, 0, 0, t.c_str(), nullptr, nullptr);
	float sp = 0.25f;
	if (need > w) {
		sp = 0.f;
		size = std::max(5.f, size * w / need);
	}
	nvgSave(vg);
	nvgIntersectScissor(vg, x - 1.f, y - 14.f, w + 1.5f, 20.f);
	gui::text(vg, f, x, y, t, size, c, NVG_ALIGN_LEFT, sp);
	nvgRestore(vg);
}

/** A field for a list parameter: click opens the list, the wheel steps. Without a list: a number, drag or wheel. */
struct ByteField : app::Knob {
	std::string label;     // in front, on the display's pages
	float labelW = 0.f;    // px
	float size = 6.6f;
	bool chevron = true;   // printed on the panel: keep clear of it
	bool boxed = false;    // draws its own box (on the display)
	const ParamDef& def() { return DEFS[paramId]; }
	bool listed() { return paramId < NUM_SOUND_PARAMS && def().list; }
	int value() { return module ? (int) std::round(module->params[paramId].getValue()) : def().def; }
	int at() {
		const NameList* n = def().list;
		for (int i = 0; i < n->n; i++)
			if ((n->values ? n->values[i] : i) == value())
				return i;
		return 0;
	}
	void set(int v) {
		float old = module->params[paramId].getValue();
		if ((int) std::round(old) == v)
			return;
		history::ParamChange* h = new history::ParamChange;
		h->name = std::string("change ") + def().name;
		h->moduleId = module->id, h->paramId = paramId, h->oldValue = old, h->newValue = (float) v;
		getParamQuantity()->setValue((float) v);
		APP->history->push(h);
	}
	int first() { // entries the parameter cannot take ("-" of the arp clock)
		return def().list->values ? 0 : def().lo;
	}
	void onButton(const ButtonEvent& e) override {
		if (e.action == GLFW_PRESS && e.button == GLFW_MOUSE_BUTTON_LEFT && module && (listed() || def().hi == 1)) {
			ParamWidget::onButton(e); // (MIDI-MAP learns it)
			e.consume(this);
			if (!listed()) {
				set(value() ? 0 : 1);
				return;
			}
			Menu* menu = createMenu();
			menu->addChild(createMenuLabel(def().name));
			const NameList* n = def().list;
			for (int i = first(); i < n->n; i++) {
				int v = n->values ? n->values[i] : i;
				if (v <= def().hi)
					menu->addChild(createCheckMenuItem(n->names[i], "", [=]() { return value() == v; }, [=]() { set(v); }));
			}
			return;
		}
		Knob::onButton(e);
	}
	void onDragStart(const DragStartEvent& e) override {
		if (!listed() && def().hi > 1)
			Knob::onDragStart(e);
	}
	void onDragMove(const DragMoveEvent& e) override {
		if (!listed() && def().hi > 1)
			Knob::onDragMove(e);
	}
	void onDragEnd(const DragEndEvent& e) override {
		if (!listed() && def().hi > 1)
			Knob::onDragEnd(e);
	}
	void onHoverScroll(const HoverScrollEvent& e) override {
		if (module && e.scrollDelta.y != 0.f) {
			int d = e.scrollDelta.y < 0.f ? 1 : -1;
			if (listed()) {
				const NameList* n = def().list;
				int i = clamp(at() + d, first(), n->n - 1);
				int v = n->values ? n->values[i] : i;
				if (v <= def().hi)
					set(v);
			}
			else
				set(clamp(value() - d, def().lo, def().hi));
			e.consume(this);
		}
	}
	void draw(const DrawArgs& args) override {}
	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer == 1) {
			NVGcontext* vg = args.vg;
			auto f = gui::boldFont();
			float y = box.size.y / 2 + size * 0.36f;
			if (!label.empty())
				gui::text(vg, f, 0.f, y, label, size - 0.4f, SOFT, NVG_ALIGN_LEFT, 0.3f);
			if (boxed) {
				nvgBeginPath(vg);
				nvgRoundedRect(vg, labelW + 0.5f, 0.5f, box.size.x - labelW - 1.f, box.size.y - 1.f, 2.f);
				nvgStrokeColor(vg, TEAL);
				nvgStrokeWidth(vg, 0.8f);
				nvgStroke(vg);
			}
			float x = labelW + mm2px(boxed ? 0.9f : 1.0f);
			fitText(vg, x, y, box.size.x - x - (chevron ? mm2px(3.2f) : 2.f), valueText(def(), value()), size, CREAM);
		}
		Knob::drawLayer(args, layer);
	}
};

/** A key that holds its state. */
struct HoldKey : app::ParamWidget {
	const char *on = "ON", *off = "OFF";
	void onButton(const ButtonEvent& e) override {
		if (e.action == GLFW_PRESS && e.button == GLFW_MOUSE_BUTTON_LEFT && module) {
			engine::ParamQuantity* pq = getParamQuantity();
			float old = pq->getValue();
			pq->setValue(old > 0.5f ? 0.f : 1.f);
			history::ParamChange* h = new history::ParamChange;
			h->name = "switch " + pq->getLabel();
			h->moduleId = module->id, h->paramId = paramId, h->oldValue = old, h->newValue = pq->getValue();
			APP->history->push(h);
			ParamWidget::onButton(e);
			e.consume(this);
			return;
		}
		ParamWidget::onButton(e);
	}
	void draw(const DrawArgs& args) override {}
	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer == 1) {
			bool lit = module && module->params[paramId].getValue() > 0.5f;
			nvgBeginPath(args.vg);
			nvgRoundedRect(args.vg, 1.2f, 1.2f, box.size.x - 2.4f, box.size.y - 2.4f, 2.f);
			nvgFillColor(args.vg, lit ? palette::pick(nvgRGB(0x35, 0xb8, 0xc6), TEAL) : KEYOFF);
			nvgFill(args.vg);
			gui::text(args.vg, gui::boldFont(), box.size.x / 2, box.size.y / 2 + 2.4f, lit ? on : off, 6.6f, lit ? WHITE : SOFT,
			          NVG_ALIGN_CENTER, 0.4f);
		}
		ParamWidget::drawLayer(args, layer);
	}
};

/** The category of the preset list. */
struct CatField : app::ParamWidget {
	Erreger* er() { return dynamic_cast<Erreger*>(module); }
	void onButton(const ButtonEvent& e) override {
		if (e.action == GLFW_PRESS && e.button == GLFW_MOUSE_BUTTON_LEFT && module) {
			ParamWidget::onButton(e);
			e.consume(this);
			Erreger* m = er();
			std::shared_ptr<const SoundSet> s = Library::get().sounds();
			Menu* menu = createMenu();
			menu->addChild(createMenuLabel("Sound category"));
			for (int i = 0; i < (int) s->cats.size(); i++)
				menu->addChild(createCheckMenuItem(s->cats[i].name, string::f("%d", (int) s->cats[i].items.size()),
				                                   [=]() { return m->cat() == i; }, [=]() { m->params[P_CAT].setValue((float) i); }));
			if (s->cats.empty())
				menu->addChild(createMenuLabel("no sounds yet"));
			return;
		}
		ParamWidget::onButton(e);
	}
	void onHoverScroll(const HoverScrollEvent& e) override {
		if (module && e.scrollDelta.y != 0.f) {
			int n = (int) Library::get().sounds()->cats.size();
			module->params[P_CAT].setValue((float) clamp(er()->cat() + (e.scrollDelta.y < 0.f ? 1 : -1), 0, std::max(0, n - 1)));
			e.consume(this);
		}
	}
	void step() override {
		if (Erreger* m = er()) { // the range is the list's
			int n = (int) Library::get().sounds()->cats.size();
			if (n > 0)
				m->paramQuantities[P_CAT]->maxValue = (float) std::max(1, n - 1);
		}
		ParamWidget::step();
	}
	void draw(const DrawArgs& args) override {}
	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer == 1) {
			std::string t = module ? er()->catName() : "LEAD";
			nvgSave(args.vg);
			nvgScissor(args.vg, 0, 0, box.size.x - mm2px(3.2f), box.size.y);
			gui::text(args.vg, gui::boldFont(), mm2px(1.6f), box.size.y / 2 + 2.6f, t, 7.2f, CREAM, NVG_ALIGN_LEFT, 0.5f);
			nvgRestore(args.vg);
		}
		ParamWidget::drawLayer(args, layer);
	}
};

struct NameEntry : ui::TextField {
	std::function<void(std::string)> done;
	void onSelectKey(const SelectKeyEvent& e) override {
		if (e.action == GLFW_PRESS && (e.key == GLFW_KEY_ENTER || e.key == GLFW_KEY_KP_ENTER)) {
			done(text);
			if (MenuOverlay* o = getAncestorOfType<MenuOverlay>())
				o->requestDelete();
			e.consume(this);
			return;
		}
		TextField::onSelectKey(e);
	}
};

/** The sounds of the category: click for the list (in groups), wheel for the next one, MIDI-MAP goes through it. */
struct SoundField : app::ParamWidget {
	genra_presel::Watch watch;
	Erreger* er() { return dynamic_cast<Erreger*>(module); }
	static void list(Menu* menu, Erreger* m, int c, std::shared_ptr<const SoundSet> s, int from, int to) {
		for (int i = from; i < to; i++) {
			std::string n = presetName(s->sounds[s->cats[c].items[i]].data());
			std::string cat = s->cats[c].name;
			menu->addChild(createCheckMenuItem(n.empty() ? "(no name)" : n, string::f("%d", i + 1),
			                                   [=]() { return m->soundCat == cat && m->soundIndex == i; },
			                                   [=]() { m->chooseSound(c, i); }));
		}
	}
	void onButton(const ButtonEvent& e) override {
		if (e.action == GLFW_PRESS && e.button == GLFW_MOUSE_BUTTON_LEFT && module) {
			ParamWidget::onButton(e);
			e.consume(this);
			Erreger* m = er();
			std::shared_ptr<const SoundSet> s = Library::get().sounds();
			int c = m->cat();
			if (c >= (int) s->cats.size())
				return;
			int n = (int) s->cats[c].items.size();
			Menu* menu = createMenu();
			menu->addChild(createMenuLabel(string::f("%s · %d sounds", s->cats[c].name.c_str(), n)));
			const int GROUP = 32;
			if (n <= GROUP)
				list(menu, m, c, s, 0, n);
			else
				for (int a = 0; a < n; a += GROUP) {
					int b = std::min(n, a + GROUP);
					std::string first = presetName(s->sounds[s->cats[c].items[a]].data());
					std::string last = presetName(s->sounds[s->cats[c].items[b - 1]].data());
					bool here = m->soundCat == s->cats[c].name && m->soundIndex >= a && m->soundIndex < b;
					menu->addChild(createSubmenuItem(string::f("%d – %d   %s … %s", a + 1, b, first.c_str(), last.c_str()),
					                                 here ? CHECKMARK_STRING : "",
					                                 [=](Menu* sub) { list(sub, m, c, s, a, b); }));
				}
			return;
		}
		ParamWidget::onButton(e);
	}
	void onHoverScroll(const HoverScrollEvent& e) override {
		if (module && e.scrollDelta.y != 0.f) {
			Erreger* m = er();
			int d = e.scrollDelta.y < 0.f ? 1 : -1;
			int n = m->hostPresetCount(), at = m->hostPresetCurrent();
			if (n > 0)
				m->loadSound(m->cat(), clamp(at < 0 ? 0 : at + d, 0, n - 1));
			e.consume(this);
		}
	}
	void step() override {
		if (Erreger* m = er()) {
			int w = watch.step(m, P_PRESETSEL, m->selCode, m->hostPresetCount());
			if (w >= 0)
				m->loadSound(m->cat(), w);
		}
		ParamWidget::step();
	}
	void draw(const DrawArgs& args) override {}
	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer == 1) {
			std::string t = "012  GLASS LEAD";
			if (Erreger* m = er()) {
				int n = m->hostPresetCount(), at = m->hostPresetCurrent();
				if (watch.want >= 0 && watch.want < n) { // the mapped knob still moves
					char name[32], st[4];
					m->hostPresetInfo(watch.want, name, sizeof(name), st, sizeof(st));
					t = string::f("%03d  %s", watch.want + 1, name);
				}
				else
					t = at >= 0 ? string::f("%03d  %s", at + 1, m->soundName.c_str()) : m->soundName;
			}
			nvgSave(args.vg);
			nvgScissor(args.vg, 0, 0, box.size.x - mm2px(3.2f), box.size.y);
			gui::text(args.vg, gui::boldFont(), mm2px(1.6f), box.size.y / 2 + 2.6f, t, 7.2f, CREAM, NVG_ALIGN_LEFT, 0.5f);
			nvgRestore(args.vg);
		}
		ParamWidget::drawLayer(args, layer);
	}
};

/** SOUND · MATRIX · ARP · SETUP. */
struct PageKeys : app::ParamWidget {
	void onButton(const ButtonEvent& e) override {
		if (e.action == GLFW_PRESS && e.button == GLFW_MOUSE_BUTTON_LEFT && module) {
			module->params[P_PAGE].setValue((float) clamp((int) (e.pos.x / (box.size.x / 4.f)), 0, 3));
			ParamWidget::onButton(e);
			e.consume(this);
			return;
		}
		ParamWidget::onButton(e);
	}
	void draw(const DrawArgs& args) override {}
	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer == 1) {
			int v = module ? (int) std::round(module->params[P_PAGE].getValue()) : 0;
			float w = box.size.x / 4.f;
			for (int i = 0; i < 4; i++) {
				nvgBeginPath(args.vg);
				nvgRoundedRect(args.vg, i * w + 0.5f, 0.5f, w - 3.f, box.size.y - 1.f, 2.f);
				if (i == v) {
					nvgFillColor(args.vg, TEAL);
					nvgFill(args.vg);
				}
				nvgStrokeColor(args.vg, TEAL);
				nvgStrokeWidth(args.vg, 0.8f);
				nvgStroke(args.vg);
				gui::text(args.vg, gui::boldFont(), i * w + (w - 3.f) / 2, box.size.y / 2 + 2.2f, PAGES[i], 6.2f, i == v ? WHITE : SOFT,
				          NVG_ALIGN_CENTER, 0.4f);
			}
		}
		ParamWidget::drawLayer(args, layer);
	}
};

struct Display : TransparentWidget {
	Erreger* module = nullptr;
	int lateSeen = 0, lateNow = 0;
	double lateAt = -10.0;
	void step() override {
		if (module) { // blocks that came too late: shown for a few seconds
			double now = system::getTime();
			int n = module->lateShown;
			if (n < lateSeen)
				lateSeen = n;
			if (now - lateAt > 4.0)
				lateNow = 0;
			if (n > lateSeen) {
				lateNow += n - lateSeen;
				lateSeen = n;
				lateAt = now;
			}
		}
		TransparentWidget::step();
	}
	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer != 1)
			return;
		NVGcontext* vg = args.vg;
		auto f = gui::boldFont();
		int page = module ? (int) std::round(module->params[P_PAGE].getValue()) : 0;
		float W = box.size.x;
		if (page == 0) {
			std::string name = module ? module->soundName : "GLASS LEAD", msg = module ? module->messageText() : "";
			std::string under = "HYPERSAW + WAVETABLE · LEAD";
			if (module)
				under = !msg.empty() ? msg
				                     : valueText(DEFS[P_O1MODE], (int) module->params[P_O1MODE].getValue()) + " + "
				                           + valueText(DEFS[P_O2MODE], (int) module->params[P_O2MODE].getValue())
				                           + (module->soundCat.empty() ? "" : " · " + module->soundCat);
			gui::text(vg, f, mm2px(3.f), mm2px(5.6f), string::uppercase(name), 13.f, CREAM, NVG_ALIGN_LEFT, 0.4f);
			gui::text(vg, f, mm2px(3.f), mm2px(9.9f), under, 6.2f, msg.empty() ? SOFT : CYAN, NVG_ALIGN_LEFT, 0.4f);
			float x0 = mm2px(58.f), w = mm2px(38.f), y0 = mm2px(13.6f), h = mm2px(4.6f);
			nvgBeginPath(vg);
			for (int i = 0; i < SCOPE; i++) {
				float v = module ? module->shown[i] / 5.f : 0.6f * std::sin(i * 0.12f) + 0.25f * std::sin(i * 0.36f + 0.6f);
				float x = x0 + w * i / (SCOPE - 1), y = y0 - clamp(v, -1.f, 1.f) * h;
				if (i == 0)
					nvgMoveTo(vg, x, y);
				else
					nvgLineTo(vg, x, y);
			}
			nvgStrokeColor(vg, CYAN);
			nvgStrokeWidth(vg, 1.2f);
			nvgLineJoin(vg, NVG_ROUND);
			nvgStroke(vg);
		}
		// the state, on every page
		std::string st = module ? module->statusText() : "OK";
		float blocks = module ? (int) module->latency + 1.f : 5.f;
		float ms = module && module->eng ? blocks * ER_BLOCK * 1000.f / APP->engine->getSampleRate() : blocks * ER_BLOCK / 48.f;
		int late = lateNow;
		std::string rows[4][2] = {{"ROM", st},
		                          {"NOTES", string::f("%d", module ? module->heldVoices : 3)},
		                          {late ? "CPU LATE" : "CPU", late ? string::f("%d", late) : string::f("%.0f %%", module ? 100.f * module->loadShown : 38.f)},
		                          {"DELAY", string::f("%.1f MS", ms)}};
		for (int i = 0; i < 4; i++) {
			float y = mm2px(4.4f + i * 4.3f);
			gui::text(vg, f, mm2px(103.f), y, rows[i][0], 6.2f, SOFT, NVG_ALIGN_LEFT, 0.4f);
			gui::text(vg, f, W - mm2px(2.5f), y, rows[i][1], 6.2f, i == 0 ? CYAN : CREAM, NVG_ALIGN_RIGHT, 0.3f);
		}
	}
};


struct ErregerWidget : ModuleWidget {
	ErregerWidget(Erreger* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Erreger.svg")));
		follow::addStrip(this, module, {P(L::IN_VOCT), P(L::IN_GATE), P(L::IN_VEL), P(L::IN_ACC), P(L::IN_SLIDE), P(L::IN_MOD),
		                                P(L::IN_CLOCK), P(L::IN_RESET)});
		Display* d = new Display;
		d->module = module;
		place(d, L::F_DISPLAY);
		addChild(d);
		PageKeys* pk = createParam<PageKeys>(mm2px(Vec(6.f, 25.2f)), module, P_PAGE);
		pk->box.size = mm2px(Vec(52.f, 4.2f));
		addParam(pk);
		pages(module);

		CatField* cf = createParam<CatField>(Vec(), module, P_CAT);
		place(cf, L::F_CAT);
		addParam(cf);
		SoundField* sf = createParam<SoundField>(Vec(), module, P_PRESETSEL);
		place(sf, L::F_PRESET);
		addParam(sf);

		struct F {
			const float* f;
			int id;
		};
		for (const F& f : {F{L::F_LFO1SHAPE, P_LFO1SHAPE}, F{L::F_LFO1DEST, P_LFO1DEST}, F{L::F_LFO2SHAPE, P_LFO2SHAPE},
		                   F{L::F_LFO2DEST, P_LFO2DEST}, F{L::F_LFO3SHAPE, P_LFO3SHAPE}, F{L::F_LFO3DEST, P_LFO3DEST},
		                   F{L::F_O1MODE, P_O1MODE}, F{L::F_O2MODE, P_O2MODE}, F{L::F_O3MODE, P_O3MODE}, F{L::F_F1TYPE, P_F1TYPE},
		                   F{L::F_F2TYPE, P_F2TYPE}, F{L::F_ROUTING, P_ROUTING}, F{L::F_ARPMODE, P_ARPMODE},
		                   F{L::F_DISTTYPE, P_DISTTYPE}, F{L::F_CHARTYPE, P_CHARTYPE}, F{L::F_CHOTYPE, P_CHOTYPE},
		                   F{L::F_PHATYPE, P_PHATYPE}, F{L::F_DELTYPE, P_DELTYPE}, F{L::F_REVTYPE, P_REVTYPE}}) {
			ByteField* w = createParam<ByteField>(Vec(), module, f.id);
			place(w, f.f);
			addParam(w);
		}
		for (const F& f : {F{L::F_DISTON, P_DISTON}, F{L::F_CHARON, P_CHARON}, F{L::F_CHOON, P_CHOON}, F{L::F_PHAON, P_PHAON},
		                   F{L::F_DELON, P_DELON}, F{L::F_REVON, P_REVON}, F{L::F_SYNC, P_SYNC}}) {
			HoldKey* w = createParam<HoldKey>(Vec(), module, f.id);
			place(w, f.f);
			addParam(w);
		}
#define KN(id) F{L::id, P_##id}
		for (const F& f : {KN(LFO1RATE), KN(LFO1AMT), KN(LFO2RATE), KN(LFO2AMT), KN(LFO3RATE), KN(LFO3AMT), KN(O1SHAPE), KN(O1WAVE),
		                   KN(O1PW), KN(O1SEMI), KN(O1FORM), KN(O1KEY), KN(O2SHAPE), KN(O2WAVE), KN(O2PW), KN(O2SEMI), KN(O2DET),
		                   KN(O2FM), KN(O3LEVEL), KN(O3SEMI), KN(O3DET), KN(OSCBAL), KN(SUB), KN(NOISE), KN(RING), KN(OSCVOL),
		                   KN(PUNCH), KN(COLOR), KN(PAN), KN(RES1), KN(RES2), KN(FENV1), KN(FENV2), KN(FBAL), KN(SATUR), KN(FKEY),
		                   KN(FVEL), KN(FENV_A), KN(FENV_D), KN(FENV_S), KN(FENV_SLOPE), KN(FENV_R), KN(AENV_A), KN(AENV_D),
		                   KN(AENV_S), KN(AENV_SLOPE), KN(AENV_R), KN(UNIVOICES), KN(UNIDET), KN(UNISPREAD), KN(ARPOCT), KN(ARPGATE),
		                   KN(DIST_A), KN(DIST_B), KN(CHAR_A), KN(CHAR_B), KN(CHO_A), KN(CHO_B), KN(PHA_A), KN(PHA_B), KN(DEL_A),
		                   KN(DEL_B), KN(REV_A), KN(REV_B)})
			addParam(createParamCentered<GTrimpot>(P(f.f), module, f.id));
		for (const F& f : {KN(CUT1), KN(CUT2)})
			addParam(createParamCentered<GKnob>(P(f.f), module, f.id));
#undef KN
		const float* ins[Erreger::NUM_INPUTS] = {L::IN_VOCT, L::IN_GATE, L::IN_VEL, L::IN_ACC, L::IN_SLIDE, L::IN_MOD, L::IN_CLOCK,
		                                         L::IN_RESET, L::IN_BEND, L::CV_CUT1, L::CV_CUT2, L::CV_RES, L::CV_WAVE1,
		                                         L::CV_WAVE2, L::CV_BAL, L::CV_FM, L::IN_L, L::IN_R};
		for (int i = 0; i < Erreger::NUM_INPUTS; i++)
			addInput(createInputCentered<PJ301MPort>(P(ins[i]), module, i));
		addOutput(createOutputCentered<PJ301MPort>(P(L::OUT_L), module, Erreger::OUT_L));
		addOutput(createOutputCentered<PJ301MPort>(P(L::OUT_R), module, Erreger::OUT_R));
	}

	void pageField(Module* m, int page, int id, float x, float y, float w, const char* label = "", float lw = 0.f) {
		ByteField* f = createParam<ByteField>(mm2px(Vec(x, y)), m, id);
		f->box.size = mm2px(Vec(w, 3.4f));
		f->label = label;
		f->labelW = mm2px(lw);
		f->boxed = true;
		f->chevron = false;
		f->size = 5.9f;
		addParam(f);
		onPage.push_back({f, page});
	}
	std::vector<std::pair<Widget*, int>> onPage;
	void pages(Module* m) {
		// MATRIX: six slots in two columns
		for (int i = 0; i < 6; i++) {
			float x = 6.f + (i / 3) * 49.f, y = 12.6f + (i % 3) * 4.0f;
			pageField(m, 1, P_M1SRC + i * 3, x, y, 20.f, string::f("%d", i + 1).c_str(), 2.6f);
			pageField(m, 1, P_M1DST + i * 3, x + 20.8f, y, 18.4f);
			pageField(m, 1, P_M1AMT + i * 3, x + 40.f, y, 7.f);
		}
		struct I {
			int page, id;
			const char* label;
			int col, row;
		};
		for (const I& i : {I{2, P_ARPMODE, "MODE", 0, 0}, I{2, P_ARPPAT, "PATTERN", 0, 1}, I{2, P_ARPCLK, "CLOCK", 0, 2},
		                   I{2, P_ARPOCT, "OCTAVES", 1, 0}, I{2, P_ARPGATE, "LENGTH", 1, 1}, I{2, P_ARPSWING, "SWING", 1, 2},
		                   I{2, P_ARPHOLD, "HOLD", 2, 0}, I{3, P_INMODE, "EXT IN", 0, 0}, I{3, P_INSEL, "CHANNEL", 0, 1},
		                   I{3, P_KEYMODE, "KEYS", 0, 2}, I{3, P_LFO1CLK, "LFO1 CLK", 1, 0}, I{3, P_LFO2CLK, "LFO2 CLK", 1, 1},
		                   I{3, P_LFO3CLK, "LFO3 CLK", 1, 2}, I{3, P_VOLUME, "VOLUME", 2, 0}, I{3, P_PORTA, "PORTAM.", 2, 1},
		                   I{3, P_BENDUP, "BEND", 2, 2}})
			pageField(m, i.page, i.id, 6.f + i.col * 32.6f, 12.6f + i.row * 4.0f, 30.8f, i.label, 13.f);
	}

	void step() override {
		if (Erreger* m = dynamic_cast<Erreger*>(module)) {
			m->uiStep();
			int page = (int) std::round(m->params[P_PAGE].getValue());
			for (auto& p : onPage)
				p.first->visible = p.second == page;
		}
		else
			for (auto& p : onPage)
				p.first->visible = false;
		ModuleWidget::step();
	}

	void appendContextMenu(Menu* menu) override {
		Erreger* m = dynamic_cast<Erreger*>(module);
		if (!m)
			return;
		m->fol.appendMenu(menu, m);
		menu->addChild(new MenuSeparator);
		Library& lib = Library::get();
		menu->addChild(createMenuLabel(lib.firmware() ? "Firmware: yours, on this computer" : "Firmware: none yet"));
		menu->addChild(createMenuLabel(string::f("Sounds: %d", (int) lib.sounds()->sounds.size())));
		menu->addChild(createMenuItem("Choose the folder with firmware and sounds …", "", [=]() {
			char* p = osdialog_file(OSDIALOG_OPEN_DIR, nullptr, nullptr, nullptr);
			if (p) {
				Library::get().import(p);
				std::free(p);
			}
		}));
		menu->addChild(createMenuItem("Open ERREGER's folder", "", []() {
			system::createDirectories(Library::dir());
			system::openDirectory(Library::dir());
		}));
		menu->addChild(createSubmenuItem("Save this sound (category USER)", "", [=](Menu* sub) {
			sub->addChild(createMenuLabel("Name (10 characters), then Enter"));
			NameEntry* t = new NameEntry;
			t->box.size.x = 160;
			t->text = m->soundName;
			t->done = [=](std::string s) {
				Sound x;
				{
					std::lock_guard<std::mutex> l(m->soundLock);
					std::memcpy(x.data(), m->edit, SINGLE_BYTES);
				}
				setPresetName(x.data(), s);
				Library::get().saveUser(x);
				std::shared_ptr<const SoundSet> set = Library::get().sounds();
				int c = set->find("USER");
				if (c >= 0)
					m->loadSound(c, (int) set->cats[c].items.size() - 1);
			};
			sub->addChild(t);
		}));
		menu->addChild(new MenuSeparator);
		menu->addChild(createIndexSubmenuItem("CLOCK input", {"Quarters (1 PPQN)", "8ths (2 PPQN)", "16ths (4 PPQN, GENRA)", "24 PPQN"},
		    [=]() { return (size_t) (m->ppqn == 1 ? 0 : m->ppqn == 2 ? 1 : m->ppqn == 24 ? 3 : 2); },
		    [=](size_t i) { m->ppqn = i == 0 ? 1 : i == 1 ? 2 : i == 3 ? 24 : 4; }));
		std::vector<std::string> names;
		for (int i = 1; i <= 12; i++)
			names.push_back(string::f("%d x 64 samples", i));
		menu->addChild(createIndexSubmenuItem("Buffer (more if CPU LATE counts up)", names,
		    [=]() { return (size_t) ((int) std::round(m->params[P_LATENCY].getValue()) - 1); },
		    [=](size_t i) { m->params[P_LATENCY].setValue((float) i + 1); }));
	}
};

} // namespace erreger

Model* modelErreger = genraModel<erreger::Erreger, erreger::ErregerWidget>("Erreger");
