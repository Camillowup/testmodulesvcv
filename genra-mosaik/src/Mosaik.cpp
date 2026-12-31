// SPDX-License-Identifier: GPL-3.0-only
// MOSAIK – a sample becomes a keyboard (GENRA Test, 31 Dec 2026). The sample is cut into slices, every slice lies on the
// key of its pitch. Follows GENRA CHOP's melody without cables; the jacks play along at the same time. Panel:
// tools/mosaik_panel.py, engine: MosaikDsp.hpp, files and KISTE: Loader.hpp.
#include "plugin.hpp"
#include "../genra/Follow.hpp"
#include "../genra/OutLimit.hpp"
#include "../genra/link/GenraPorts.hpp"
#include "../genra/ui/GenraUI.hpp"
#include "../genra/ui/PresetBank.hpp"
#include "Loader.hpp"
#include "MosaikLayout.hpp"
#include "Presets.hpp"
#include <condition_variable>
#include <mutex>
#include <osdialog.h>
#include <thread>

namespace mosaik {

namespace L = molay;
namespace gui = genra_ui;

static const NVGcolor CREAM = nvgRGB(0xec, 0xe7, 0xda), SOFT = nvgRGB(0xb9, 0xb4, 0xa6), INK = nvgRGB(0x1b, 0x1a, 0x19),
                      WHITE = nvgRGB(0xff, 0xff, 0xff), CYAN = nvgRGB(0x3d, 0xc9, 0xff);
static const NVGcolor ZONE[3] = {nvgRGB(0x6c, 0xc4, 0x6c), nvgRGB(0x3d, 0xc9, 0xfe), nvgRGB(0xe8, 0x7c, 0xa8)};
static const double MAX_SECONDS = 600;
static const int MAX_FILES = 64;

enum Source { S_KISTE, S_FILE, S_FOLDER, NUM_SOURCES };
static const char* const SOURCE_NAMES[NUM_SOURCES] = {"KISTE", "FILE", "FOLDER"};

static float seconds(float x) { return 0.001f * std::pow(10.f, 4.f * clamp(x, 0.f, 1.f)); }

struct TimeQuantity : ParamQuantity {
	std::string getDisplayValueString() override {
		float s = seconds(getValue());
		return s < 1.f ? string::f("%.3g ms", s * 1000.f) : string::f("%.3g s", s);
	}
	void setDisplayValueString(std::string s) override {
		float x = (float) std::atof(s.c_str());
		if (s.find("ms") == std::string::npos && s.find('s') != std::string::npos)
			x *= 1000.f;
		setValue(std::log10(std::max(1.f, x)) / 4.f);
	}
};

struct Mosaik : Module, follow::Host {
	enum ParamId { // the first NUM_KNOBS are what a preset holds (Presets.hpp)
		VARIETY_PARAM, TRANSP_PARAM, OCT_PARAM, SLICE_PARAM, VOICE_PARAM, MODE_PARAM, ATK_PARAM, DEC_PARAM, SUS_PARAM, REL_PARAM,
		TUNE_PARAM, LEVEL_PARAM, PRESETSEL_PARAM, SOURCE_PARAM, STEM_PARAM, LOAD_PARAM, FOLDER_PARAM, NUM_PARAMS
	};
	enum InputId {
		VOCT_INPUT, GATE_INPUT, VEL_INPUT, VAR_INPUT, TRANSP_INPUT, SLICE_INPUT, TUNE_INPUT, ATK_INPUT, DEC_INPUT, SUS_INPUT,
		REL_INPUT, NUM_INPUTS
	};
	enum OutputId { L_OUTPUT, R_OUTPUT, NUM_OUTPUTS };
	static_assert(PRESETSEL_PARAM == NUM_KNOBS, "a preset holds every knob");
	genra_presets::Bank bank;

	// ---- what to load (UI thread and patch), what is loaded (worker)
	std::mutex reqMx;
	std::condition_variable reqCv;
	std::vector<std::string> files; // FILE: one or several, dropped or chosen
	std::string folder;
	uint32_t reload = 0;
	std::atomic<bool> quit{false}, cancel{false};
	std::atomic<float> fineWant{0.5f};
	std::atomic<int> sourceWant{0}, stemWant{0};
	std::thread worker;

	std::mutex pubMx;
	std::shared_ptr<const Keys> pending; // for the audio thread and the display
	std::string status;                  // "" fine
	std::atomic<bool> fresh{false};
	std::atomic<float> progress{-1.f}; // 0..1 while listening to the sample
	std::atomic<int> stemsThere{0};    // bits: KISTE's stems saved for this loop
	std::atomic<int> stemNow{FULL};

	// ---- playing (audio thread)
	Player player;
	Controls ctl;
	struct Src {
		bool gate = false;
		float note = 0.f;
	};
	Src src[20]; // 0..15 the jacks, 16..19 the followed track while cables are in the jacks
	std::atomic<int> mouse{-1}; // a key (0..127) or 1000 + a slice held on the display
	int mouseWas = -1;
	int div = 0;
	std::atomic<int> shownNote[Player::VOICES], shownSlice[Player::VOICES];

	Mosaik() {
		config(NUM_PARAMS, NUM_INPUTS, NUM_OUTPUTS, 0);
		configParam(VARIETY_PARAM, 0.f, 1.f, 0.5f, "Variety (0: always the clearest slice of a key; up: more and more take turns)", "%", 0.f, 100.f);
		configParam(TRANSP_PARAM, 0.f, 12.f, 4.f, "Max transpose (a missing note borrows a slice from this far; beyond it another note of the chord plays)", " semitones");
		configParam(OCT_PARAM, -3.f, 3.f, 0.f, "Octave");
		configParam(SLICE_PARAM, 0.f, 1.f, 0.5f, "Slice (left: long slices, right: short ones)", "%", 0.f, 100.f);
		configSwitch(VOICE_PARAM, 0.f, 1.f, 1.f, "Voices", {"Mono", "Poly (8)"});
		configSwitch(MODE_PARAM, 0.f, 1.f, 0.f, "Play", {"Shot (the slice once)", "Hold (as long as the gate)"});
		configParam<TimeQuantity>(ATK_PARAM, 0.f, 1.f, 0.f, "Attack");
		configParam<TimeQuantity>(DEC_PARAM, 0.f, 1.f, 1.f, "Decay (SHOT: fully up = the slice as it is)");
		configParam(SUS_PARAM, 0.f, 1.f, 1.f, "Sustain (HOLD only)", "%", 0.f, 100.f);
		configParam<TimeQuantity>(REL_PARAM, 0.f, 1.f, 0.4f, "Release (HOLD only)");
		configParam(TUNE_PARAM, -1.f, 1.f, 0.f, "Tune", " cents", 0.f, 100.f);
		configParam(LEVEL_PARAM, 0.f, 1.f, 0.75f, "Level", "%", 0.f, 100.f);
		paramQuantities[TRANSP_PARAM]->snapEnabled = paramQuantities[OCT_PARAM]->snapEnabled = true;
		genra_presel::config(this, PRESETSEL_PARAM);
		configSwitch(SOURCE_PARAM, 0.f, NUM_SOURCES - 1.f, 0.f, "Source", {"KISTE (the loop playing there)", "File", "Folder"});
		configSwitch(STEM_PARAM, 0.f, NUM_STEMS - 1.f, 0.f, "Stem (from KISTE, if saved there)", {"Full", "Vocal", "Bass", "Other"});
		configButton(LOAD_PARAM, "Load a file (or drop files on the module)");
		configButton(FOLDER_PARAM, "Load a folder: all its files on one keyboard");
		for (int i : {(int) SOURCE_PARAM, (int) STEM_PARAM, (int) LOAD_PARAM, (int) FOLDER_PARAM, (int) LEVEL_PARAM, (int) TUNE_PARAM})
			paramQuantities[i]->randomizeEnabled = false;
		configInput(VOCT_INPUT, "V/Oct (polyphonic)");
		configInput(GATE_INPUT, "Gate (polyphonic)");
		configInput(VEL_INPUT, "Velocity (0–10 V)");
		configInput(VAR_INPUT, "Variety CV (10 V: the whole range)");
		configInput(TRANSP_INPUT, "Max transpose CV (10 V: 12 semitones)");
		configInput(SLICE_INPUT, "Slice CV (10 V: the whole range; cuts anew when it rests)");
		configInput(TUNE_INPUT, "Tune CV (1 V/oct, also while a note plays)");
		configInput(ATK_INPUT, "Attack CV");
		configInput(DEC_INPUT, "Decay CV");
		configInput(SUS_INPUT, "Sustain CV");
		configInput(REL_INPUT, "Release CV");
		configOutput(L_OUTPUT, "Left (alone: mono)");
		configOutput(R_OUTPUT, "Right");

		srcName = "MOSAIK";
		audioL = L_OUTPUT;
		audioR = R_OUTPUT;
		fol.bind(VOCT_INPUT, follow::VOCT);
		fol.bind(GATE_INPUT, follow::GATE);
		fol.bind(VEL_INPUT, follow::VEL);
		fol.track = follow::T_MEL; // a new MOSAIK plays the melody right away

		genra_presets::Factory f;
		f.count = NUM_PRESETS;
		f.style = [](int i) { return PRESETS[i].style; };
		f.name = [](int i) { return PRESETS[i].name; };
		f.info = [](int i) { return PRESETS[i].info; };
		f.values = [](int i, float* v) { std::copy(PRESETS[i].v, PRESETS[i].v + NUM_KNOBS, v); };
		f.flat = true;
		bank.sel = PRESETSEL_PARAM;
		bank.init(this, f, asset::user("Genra/MosaikPresets"));
		for (int i = 0; i < Player::VOICES; i++)
			shownNote[i] = shownSlice[i] = -1;
	}
	~Mosaik() {
		quit = cancel = true;
		reqCv.notify_all();
		if (worker.joinable())
			worker.join();
	}
	void onAdd(const AddEvent& e) override { // (not in the module browser)
		if (!worker.joinable())
			worker = std::thread([this]() { work(); });
	}
	void onRemove(const RemoveEvent& e) override { follow::gone(this); }
	void onPortChange(const PortChangeEvent& e) override { fol.portChange(e); }
	void onReset(const ResetEvent& e) override {
		Module::onReset(e);
		bank.reset();
	}

	int hostPresetCount() override { return bank.count(); }
	void hostPresetInfo(int i, char* name, int nl, char* style, int sl) override {
		follow::putStr(name, nl, bank.nameOf(i).c_str());
		follow::putStr(style, sl, i >= 0 && i < NUM_PRESETS ? PRESETS[i].style : "");
	}
	int hostPresetCurrent() override { return bank.preset; }
	void hostPresetLoad(int i) override { bank.load(i); }

	// ---------------------------------------------------------------- loading (UI thread)
	void loadFiles(const std::vector<std::string>& f) {
		{
			std::lock_guard<std::mutex> l(reqMx);
			files = f;
			if ((int) files.size() > MAX_FILES)
				files.resize(MAX_FILES);
			reload++;
			cancel = true;
		}
		params[SOURCE_PARAM].setValue(S_FILE);
		sourceWant = S_FILE;
		reqCv.notify_all();
	}
	void loadFolder(const std::string& d) {
		{
			std::lock_guard<std::mutex> l(reqMx);
			folder = d;
			reload++;
			cancel = true;
		}
		params[SOURCE_PARAM].setValue(S_FOLDER);
		sourceWant = S_FOLDER;
		reqCv.notify_all();
	}
	void chooseFile() {
		std::string start;
		{
			std::lock_guard<std::mutex> l(reqMx);
			start = !files.empty() ? system::getDirectory(files[0]) : folder;
		}
		osdialog_filters* flt = osdialog_filters_parse("Audio:wav,mp3,flac");
		char* p = osdialog_file(OSDIALOG_OPEN, start.empty() ? nullptr : start.c_str(), nullptr, flt);
		osdialog_filters_free(flt);
		if (p) {
			loadFiles({p});
			std::free(p);
		}
	}
	void chooseFolder() {
		std::string start;
		{
			std::lock_guard<std::mutex> l(reqMx);
			start = folder;
		}
		char* p = osdialog_file(OSDIALOG_OPEN_DIR, start.empty() ? nullptr : start.c_str(), nullptr, nullptr);
		if (p) {
			loadFolder(p);
			std::free(p);
		}
	}
	bool loadWas = false, folderWas = false;
	void uiStep() {
		// (the keys LOAD and FOLDER, also when a MIDI controller presses them)
		bool a = params[LOAD_PARAM].getValue() > 0.5f, b = params[FOLDER_PARAM].getValue() > 0.5f;
		bool pa = a && !loadWas, pb = b && !folderWas;
		loadWas = a, folderWas = b;
		if (pa || pb) {
			params[pa ? LOAD_PARAM : FOLDER_PARAM].setValue(0.f); // the dialog swallows the mouse button going up
			loadWas = folderWas = false;
			if (pa)
				chooseFile();
			else
				chooseFolder();
		}
	}

	// ---------------------------------------------------------------- the worker
	void say(const std::string& s) {
		std::lock_guard<std::mutex> l(pubMx);
		status = s;
	}
	void work() {
		std::vector<std::shared_ptr<const Keys>> alive; // every set until nobody plays it: freed here, never in process()
		std::shared_ptr<const Analysis> an;
		std::string anId, name;
		int nFiles = 1;
		float fineDone = -1.f, fineSeen = -1.f;
		uint64_t kStamp = 0, kSeen = 0;
		double stemsAt = 0;
		KisteLoop kl;
		std::shared_ptr<Audio> kFull; // KISTE's loop, for the stems
		auto publish = [&](std::shared_ptr<const Keys> k) {
			std::lock_guard<std::mutex> l(pubMx);
			if (k)
				alive.push_back(k);
			pending = k;
			fresh = true;
		};
		while (!quit) {
			std::vector<std::string> fs;
			std::string dir;
			uint32_t serial;
			{
				std::unique_lock<std::mutex> l(reqMx);
				reqCv.wait_for(l, std::chrono::milliseconds(150));
				cancel = quit.load();
				fs = files, dir = folder, serial = reload;
			}
			if (quit)
				break;
			for (size_t i = 0; i < alive.size();) // the UI may hold one for a moment: next time
				if (alive[i].use_count() == 1)
					alive.erase(alive.begin() + i);
				else
					i++;
			int so = sourceWant;
			std::string id, nm;
			if (so == S_KISTE) {
				uint64_t s = stamp(KisteLoop::wavPath());
				bool rests = s == kSeen; // written completely
				kSeen = s;
				if (s && !rests)
					continue;
				double now = system::getTime();
				if (s && (s != kStamp || !kFull || now - stemsAt > 3.0)) {
					if (s != kStamp || !kFull) {
						std::shared_ptr<Audio> a = std::make_shared<Audio>();
						std::string err;
						if (!decode(KisteLoop::wavPath(), *a, err, MAX_SECONDS))
							continue; // (being replaced right now)
						kFull = a, kStamp = s;
					}
					stemsAt = now;
					kl.read(*kFull);
					int bits = 1;
					for (int i = 1; i < NUM_STEMS; i++)
						bits |= !kl.stem[i].empty() ? 1 << i : 0;
					stemsThere = bits;
				}
				int st = stemWant;
				if (st && !(stemsThere >> st & 1))
					st = FULL;
				stemNow = st;
				id = s ? string::f("k%llu/%d", (unsigned long long) s, st) : "none";
			}
			else {
				stemsThere = 0;
				stemNow = FULL;
				id = so == S_FILE ? (fs.empty() ? "none" : string::f("f%u", serial)) : dir.empty() ? "none" : string::f("d%u", serial);
			}
			if (id != anId) {
				if (id == "none") {
					anId = id, an = nullptr;
					publish(nullptr);
					say("");
					continue;
				}
				progress = 0.f;
				say("");
				std::shared_ptr<Audio> a = std::make_shared<Audio>();
				std::vector<int64_t> joints;
				std::string err;
				nFiles = 0;
				if (so == S_KISTE) {
					int st = stemNow;
					nm = kl.title.empty() ? "KISTE" : kl.title;
					if (st == FULL)
						a = kFull;
					else if (!decode(kl.stem[st], *a, err, MAX_SECONDS))
						err = "";
					if (a->L.empty()) {
						progress = -1.f;
						stemsAt = 0; // the stem has gone: look again
						continue;
					}
					nFiles = 1;
				}
				else {
					std::vector<std::string> list = so == S_FILE ? fs : listFolder(dir, MAX_FILES);
					for (const std::string& f : list) {
						double left = MAX_SECONDS - (a->L.empty() ? 0.0 : a->frames() / a->sr);
						if (cancel || left < 0.2)
							break;
						Audio one;
						if (!decode(f, one, err, left))
							continue;
						if (!a->L.empty())
							joints.push_back((int64_t) a->frames());
						append(*a, one);
						nFiles++;
					}
					nm = string::uppercase(so == S_FILE ? (list.size() == 1 ? system::getStem(list[0]) : string::f("%d files", (int) list.size()))
					                                    : system::getFilename(dir));
					if (cancel) {
						progress = -1.f;
						continue;
					}
				}
				if (a->L.empty()) {
					anId = id, an = nullptr;
					progress = -1.f;
					publish(nullptr);
					say(!err.empty() ? err : "NO WAV, MP3 OR FLAC IN THIS FOLDER");
					continue;
				}
				std::shared_ptr<Analysis> n = analyse(a, joints, &cancel, &progress);
				if (!n) {
					progress = -1.f;
					continue;
				}
				an = n, anId = id, name = nm;
				fineDone = -1.f;
			}
			float fine = std::round(fineWant * 24.f) / 24.f;
			if (an && (fineDone < 0.f || (fine != fineDone && fine == fineSeen))) {
				std::shared_ptr<Keys> k = cut(an, fine, &cancel);
				if (k) {
					k->name = name, k->files = nFiles;
					fineDone = fine;
					say(k->used ? "" : "NO CLEAR NOTES IN THIS SAMPLE");
					publish(k);
				}
				progress = -1.f;
			}
			fineSeen = fine;
		}
	}

	// ---------------------------------------------------------------- audio
	void control(int64_t frame) {
		auto kn = [&](int p, int in, float per = 0.1f) { return params[p].getValue() + inputs[in].getVoltage() * per; };
		ctl.variety = clamp(kn(VARIETY_PARAM, VAR_INPUT), 0.f, 1.f);
		ctl.reach = clamp((int) std::round(kn(TRANSP_PARAM, TRANSP_INPUT, 1.2f)), 0, 12);
		ctl.octave = (int) std::round(params[OCT_PARAM].getValue());
		ctl.poly = params[VOICE_PARAM].getValue() > 0.5f;
		ctl.hold = params[MODE_PARAM].getValue() > 0.5f;
		ctl.a = std::max(0.0015f, seconds(kn(ATK_PARAM, ATK_INPUT)));
		float d = kn(DEC_PARAM, DEC_INPUT);
		ctl.d = seconds(d);
		ctl.noDecay = d > 0.985f;
		ctl.s = clamp(kn(SUS_PARAM, SUS_INPUT), 0.f, 1.f);
		ctl.r = std::max(0.004f, seconds(kn(REL_PARAM, REL_INPUT)));
		ctl.tune = params[TUNE_PARAM].getValue() + clamp(inputs[TUNE_INPUT].getVoltage(), -5.f, 5.f) * 12.f;
		fineWant = clamp(kn(SLICE_PARAM, SLICE_INPUT), 0.f, 1.f);
		sourceWant = clamp((int) std::round(params[SOURCE_PARAM].getValue()), 0, NUM_SOURCES - 1);
		stemWant = clamp((int) std::round(params[STEM_PARAM].getValue()), 0, NUM_STEMS - 1);
		// the chord GENRA CHOP plays right now: where a note is out of reach, one of its notes plays
		int chord = 0;
		if (fol.active()) {
			const float* v = follow::genraFrame(fol.genra, genraports::PAD_VOCT_OUTPUT, frame);
			const float* g = follow::genraFrame(fol.genra, genraports::PAD_GATE_OUTPUT, frame);
			for (int i = 0; v && g && i < genraports::PUB_CHANNELS; i++)
				if (g[i] >= 1.f)
					chord |= 1 << (((int) std::round(v[i] * 12.f) % 12 + 12) % 12);
		}
		if (chord)
			ctl.chord = chord; // (kept while the pads rest)
		else if (!fol.active())
			ctl.chord = 0;
	}
	void note(int i, bool gate, float volts, float vel) {
		Src& s = src[i];
		float n = clamp(volts * 12.f + 60.f, 0.f, 127.f);
		if (gate && (!s.gate || std::fabs(n - s.note) > 0.6f)) {
			s.note = n;
			player.on(i, n, vel, ctl);
		}
		else if (!gate && s.gate)
			player.off(i);
		s.gate = gate;
	}
	void process(const ProcessArgs& args) override {
		fol.process(this, args.frame); // FOLLOW GENRA: the jacks without a cable
		if (div-- <= 0) {
			div = 31;
			player.setRate(args.sampleRate);
			control(args.frame);
			Player::Shown sh[Player::VOICES];
			int n = player.shown(sh, Player::VOICES);
			for (int i = 0; i < Player::VOICES; i++)
				shownNote[i] = i < n ? sh[i].note : -1, shownSlice[i] = i < n ? sh[i].slice : -1;
			if (fresh) {
				std::unique_lock<std::mutex> l(pubMx, std::try_to_lock);
				if (l.owns_lock()) {
					fresh = false;
					player.setKeys(pending);
				}
			}
		}
		auto high = [](float v, bool was) { return v >= 1.f || (was && v > 0.1f); };
		int ch = std::min(16, std::max(inputs[GATE_INPUT].getChannels(), inputs[GATE_INPUT].isConnected() ? inputs[VOCT_INPUT].getChannels() : 0));
		bool velIn = inputs[VEL_INPUT].isConnected();
		for (int i = 0; i < 16; i++) {
			bool g = i < ch && high(inputs[GATE_INPUT].getPolyVoltage(i), src[i].gate);
			if (g || src[i].gate)
				note(i, g, inputs[VOCT_INPUT].getPolyVoltage(i), velIn ? clamp(inputs[VEL_INPUT].getPolyVoltage(i) * 0.1f, 0.f, 1.f) : 0.8f);
		}
		// a cable in GATE: somebody plays along, the followed track goes on
		bool both = fol.active() && fol.drv.size() > 1 && fol.drv[1].cable;
		const float *fv = nullptr, *fg = nullptr, *fl = nullptr;
		int fc = 0;
		if (both) {
			int t = fol.track.load();
			follow::Src sg = follow::genraOut(t, follow::GATE);
			fc = std::min(4, sg.channels);
			fg = follow::genraFrame(fol.genra, sg.id, args.frame);
			fv = follow::genraFrame(fol.genra, follow::genraOut(t, follow::VOCT).id, args.frame);
			fl = follow::genraFrame(fol.genra, follow::genraOut(t, follow::VEL).id, args.frame);
		}
		for (int i = 0; i < 4; i++) {
			bool g = fg && fv && i < fc && high(fg[i], src[16 + i].gate);
			if (g || src[16 + i].gate)
				note(16 + i, g, g ? fv[i] : 0.f, fl ? clamp(fl[0] * 0.1f, 0.f, 1.f) : 0.8f);
		}
		int m = mouse;
		if (m != mouseWas) {
			player.off(20);
			if (m >= 1000)
				player.onSlice(20, m - 1000, 0.8f, ctl);
			else if (m >= 0)
				player.on(20, (float) (m - 12 * ctl.octave), 0.8f, ctl);
			mouseWas = m;
		}
		float l, r;
		player.process(ctl, l, r);
		float lev = params[LEVEL_PARAM].getValue();
		float g = 16.f * lev * lev * bank.gain;
		l = genra_out::limit(l * g), r = genra_out::limit(r * g);
		bool stereo = outputs[R_OUTPUT].isConnected() || pulled(args.frame);
		outputs[L_OUTPUT].setVoltage(stereo ? l : 0.5f * (l + r));
		outputs[R_OUTPUT].setVoltage(r);
	}

	json_t* dataToJson() override {
		json_t* j = json_object();
		{
			std::lock_guard<std::mutex> l(reqMx);
			json_t* a = json_array();
			for (const std::string& f : files)
				json_array_append_new(a, json_string(f.c_str()));
			json_object_set_new(j, "files", a);
			json_object_set_new(j, "folder", json_string(folder.c_str()));
		}
		bank.toJson(j);
		fol.toJson(j);
		return j;
	}
	void dataFromJson(json_t* j) override {
		{
			std::lock_guard<std::mutex> l(reqMx);
			std::vector<std::string> f;
			json_t* a = json_object_get(j, "files");
			for (size_t i = 0; i < json_array_size(a); i++)
				if (const char* s = json_string_value(json_array_get(a, i)))
					f.push_back(s);
			json_t* d = json_object_get(j, "folder");
			std::string dir = json_is_string(d) ? json_string_value(d) : "";
			if (f != files || dir != folder) { // (undo and presets bring the same ones: nothing to load)
				files = f, folder = dir;
				reload++;
				cancel = true;
			}
		}
		bank.selCode++;
		bank.fromJson(j);
		fol.fromJson(j);
		reqCv.notify_all();
	}
};

// ------------------------------------------------------------------------------------------------ widgets
static Vec P(const float* p) { return mm2px(Vec(p[0], p[1])); }
static void place(Widget* w, const float* f) {
	w->box.pos = mm2px(Vec(f[0], f[1]));
	w->box.size = mm2px(Vec(f[2], f[3]));
}
static void setUndo(app::ParamWidget* w, float v) {
	engine::ParamQuantity* pq = w->getParamQuantity();
	if (!pq)
		return;
	float old = pq->getValue();
	if (old == v)
		return;
	pq->setValue(v);
	history::ParamChange* h = new history::ParamChange;
	h->name = "change " + pq->getLabel();
	h->moduleId = w->module->id, h->paramId = w->paramId, h->oldValue = old, h->newValue = pq->getValue();
	APP->history->push(h);
}
static NVGcolor accent() { return palette::LOOK == palette::RETRO ? nvgRGB(0xc8, 0x31, 0x2b) : CYAN; }

/** MONO | POLY, SHOT | HOLD: a click on a name picks it. */
struct Tabs : app::ParamWidget {
	const char* names[2] = {"", ""};
	int sample = 1;
	void onButton(const ButtonEvent& e) override {
		if (e.action == GLFW_PRESS && e.button == GLFW_MOUSE_BUTTON_LEFT && module) {
			ParamWidget::onButton(e); // (MIDI-MAP learns it)
			setUndo(this, e.pos.x > box.size.x / 2 ? 1.f : 0.f);
			e.consume(this);
			return;
		}
		ParamWidget::onButton(e);
	}
	void onHoverScroll(const HoverScrollEvent& e) override {
		if (module && e.scrollDelta.y != 0.f) {
			setUndo(this, e.scrollDelta.y < 0.f ? 1.f : 0.f);
			e.consume(this);
		}
	}
	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer == 1) {
			int v = module ? (int) std::round(module->params[paramId].getValue()) : sample;
			float w = box.size.x / 2;
			nvgBeginPath(args.vg); // (over the field printed on the panel, with its arrow)
			nvgRoundedRect(args.vg, 0, 0, box.size.x, box.size.y, 2.6f);
			nvgFillColor(args.vg, palette::LOOK == palette::RETRO ? nvgRGB(0x3b, 0x3a, 0x38) : nvgRGB(0x14, 0x15, 0x19));
			nvgFill(args.vg);
			for (int i = 0; i < 2; i++) {
				if (i == v) {
					nvgBeginPath(args.vg);
					nvgRoundedRect(args.vg, i * w + 1.2f, 1.2f, w - 2.4f, box.size.y - 2.4f, 2.f);
					nvgFillColor(args.vg, accent());
					nvgFill(args.vg);
				}
				bool dark = i == v && palette::LOOK != palette::RETRO;
				gui::text(args.vg, gui::boldFont(), (i + 0.5f) * w, box.size.y / 2 + 2.6f, names[i], 7.4f, dark ? nvgRGB(0x0b, 0x0c, 0x0f) : CREAM,
				          NVG_ALIGN_CENTER, 0.6f);
			}
		}
		ParamWidget::drawLayer(args, layer);
	}
};

/** SOURCE and STEM. */
struct Field : app::ParamWidget {
	const char* const* names = nullptr;
	const char* label = "";
	int n = 3;
	bool stem = false;
	Mosaik* mo() { return dynamic_cast<Mosaik*>(module); }
	bool can(int i) { return !stem || i == 0 || (mo() && mo()->stemsThere >> i & 1); }
	int value() {
		if (!module)
			return 0;
		return stem ? (int) mo()->stemNow : (int) std::round(module->params[paramId].getValue()); // STEM: what is heard
	}
	void onButton(const ButtonEvent& e) override {
		if (e.action == GLFW_PRESS && e.button == GLFW_MOUSE_BUTTON_LEFT && module) {
			ParamWidget::onButton(e);
			e.consume(this);
			Menu* menu = createMenu();
			menu->addChild(createMenuLabel(stem ? "Stem of KISTE's loop" : "Where the sample comes from"));
			for (int i = 0; i < n; i++)
				menu->addChild(createCheckMenuItem(names[i], "", [=]() { return value() == i; }, [=]() { setUndo(this, (float) i); }, !can(i)));
			if (stem && mo()->stemsThere <= 1)
				menu->addChild(createMenuLabel("None there: in KISTE GENERATE STEMS, then right-click › Save all four stems"));
			return;
		}
		ParamWidget::onButton(e);
	}
	void onHoverScroll(const HoverScrollEvent& e) override {
		if (module && e.scrollDelta.y != 0.f) {
			int d = e.scrollDelta.y < 0.f ? 1 : -1;
			for (int i = value() + d; i >= 0 && i < n; i += d)
				if (can(i)) {
					setUndo(this, (float) i);
					break;
				}
			e.consume(this);
		}
	}
	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer == 1) {
			float y = box.size.y / 2 + 2.6f;
			bool dim = stem && module && mo()->stemsThere <= 1;
			gui::text(args.vg, gui::boldFont(), mm2px(2.f), y, names[value()], 7.4f, dim ? SOFT : CREAM, NVG_ALIGN_LEFT, 0.6f);
			gui::text(args.vg, gui::boldFont(), box.size.x - mm2px(5.6f), y - 0.4f, label, 5.8f, SOFT, NVG_ALIGN_RIGHT, 0.4f);
		}
		ParamWidget::drawLayer(args, layer);
	}
};

/** LOAD and FOLDER, as KISTE's keys. */
struct Key : app::Switch {
	Key() {
		momentary = true;
		box.size = mm2px(Vec(8.8f, 7.2f));
	}
	void draw(const DrawArgs& args) override {
		bool down = module && module->params[paramId].getValue() > 0.5f;
		nvgBeginPath(args.vg);
		nvgRoundedRect(args.vg, 0, 0, box.size.x, box.size.y, 3.f);
		nvgFillColor(args.vg, nvgRGB(0x2a, 0x29, 0x28));
		nvgFill(args.vg);
		nvgBeginPath(args.vg);
		nvgRoundedRect(args.vg, 1.5f, 1.5f, box.size.x - 3.f, box.size.y - 3.f, 2.4f);
		nvgFillColor(args.vg, down ? CREAM : SOFT);
		nvgFill(args.vg);
	}
};

/** SUSTAIN and RELEASE do nothing in SHOT: a veil over them. */
struct Veil : widget::TransparentWidget {
	Module* module = nullptr;
	void draw(const DrawArgs& args) override {
		if (!module || module->params[Mosaik::MODE_PARAM].getValue() > 0.5f)
			return;
		nvgBeginPath(args.vg);
		nvgRect(args.vg, 0, 0, box.size.x, box.size.y);
		nvgFillColor(args.vg, palette::LOOK == palette::RETRO ? nvgRGBA(0xcd, 0xc6, 0xb3, 0xa8) : nvgRGBA(0x21, 0x23, 0x29, 0xa8));
		nvgFill(args.vg);
	}
};

struct Display : widget::OpaqueWidget {
	Mosaik* module = nullptr;
	std::shared_ptr<const Keys> k;
	float env[4] = {-1, -1, -1, -1};
	double envAt = -10;
	bool pressed = false;
	Vec at;
	// the picture's lines (px)
	float x0() { return mm2px(1.5f); }
	float w() { return box.size.x - mm2px(3.f); }
	float waveY() { return mm2px(4.4f); }
	float waveH() { return mm2px(7.4f); }
	float keyY() { return mm2px(15.0f); }
	float keyH() { return mm2px(5.2f); }

	/** The keys shown: from C to C, two octaves or more, around what there is. */
	void range(int& lo, int& n) {
		int a = k && k->used ? k->lo : 48, b = k && k->used ? k->hi : 72;
		if (b - a > 48) { // the 4 octaves with the most slices
			int best = -1, from = a;
			for (int s = a / 12 * 12; s + 48 <= b + 12; s += 12) {
				int c = 0;
				for (int i = s; i <= s + 48 && i < 128; i++)
					c += (int) k->key[i].size();
				if (c > best)
					best = c, from = s;
			}
			lo = from, n = 49;
			return;
		}
		lo = a / 12 * 12;
		n = std::max(25, (int) std::ceil((b - lo) / 12.f) * 12 + 1);
		if (n > 49)
			n = 49;
	}
	NVGcolor zone(int note, int lo, int n) { return ZONE[clamp((note - lo) * 3 / n, 0, 2)]; }

	void step() override {
		if (module) {
			{
				std::lock_guard<std::mutex> l(module->pubMx);
				k = module->pending;
			}
			for (int i = 0; i < 4; i++) {
				float v = module->params[Mosaik::ATK_PARAM + i].getValue();
				if (env[i] >= 0.f && v != env[i])
					envAt = system::getTime();
				env[i] = v;
			}
		}
		OpaqueWidget::step();
	}
	void press(Vec p) {
		int hit = -1;
		if (module && k && k->used) {
			int lo, n;
			range(lo, n);
			float x = (p.x - x0()) / w();
			if (x >= 0.f && x < 1.f) {
				if (p.y >= keyY())
					hit = lo + (int) (x * n);
				else if (p.y >= waveY()) {
					int s = k->colSlice[clamp((int) (x * COLUMNS), 0, COLUMNS - 1)];
					if (s >= 0 && k->slices[s].pitch >= 0)
						hit = 1000 + s;
				}
			}
		}
		if (module)
			module->mouse = hit;
	}
	void onButton(const ButtonEvent& e) override {
		if (e.button == GLFW_MOUSE_BUTTON_LEFT && e.action == GLFW_PRESS) {
			pressed = true;
			at = e.pos;
			press(at);
			e.consume(this);
			return;
		}
		if (e.button == GLFW_MOUSE_BUTTON_LEFT)
			OpaqueWidget::onButton(e);
	}
	void onDragMove(const DragMoveEvent& e) override { // over the keys with the button held
		if (!pressed || e.button != GLFW_MOUSE_BUTTON_LEFT)
			return;
		at = at.plus(e.mouseDelta.div(getAbsoluteZoom()));
		press(at);
	}
	void onDragEnd(const DragEndEvent& e) override {
		pressed = false;
		if (module)
			module->mouse = -1;
	}

	void rect(NVGcontext* vg, float x, float y, float w, float h, float r, NVGcolor c) {
		nvgBeginPath(vg);
		nvgRoundedRect(vg, x, y, w, h, r);
		nvgFillColor(vg, c);
		nvgFill(vg);
	}
	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer != 1)
			return;
		NVGcontext* vg = args.vg;
		auto f = gui::boldFont();
		nvgSave(vg);
		nvgIntersectScissor(vg, 0, 0, box.size.x, box.size.y);
		std::string msg, name, info;
		float pr = module ? (float) module->progress : -1.f;
		if (module) {
			std::lock_guard<std::mutex> l(module->pubMx);
			msg = module->status;
		}
		if (pr >= 0.f)
			msg = string::f("LISTENING TO THE SAMPLE … %d %%", (int) (pr * 100.f));
		else if (!k && msg.empty())
			msg = module && module->sourceWant != S_KISTE ? "DROP A SONG, A VOCAL OR A FOLDER HERE" : "PLAY A LOOP IN KISTE · OR DROP A SONG OR A VOCAL HERE";
		if (k) {
			int s = (int) std::lround(k->an->audio->frames() / k->an->audio->sr);
			name = k->name + string::f(" · %d:%02d", s / 60, s % 60) + (k->tonic >= 0 ? " · " + keyName(k->tonic) : "");
			info = (k->files > 1 ? string::f("%d FILES · ", k->files) : "") + string::f("%d SLICES · %d KEYS", k->used, k->keysUsed);
		}
		float iw = gui::text(vg, f, box.size.x - mm2px(1.5f), mm2px(3.1f), msg.empty() ? info : "", 6.6f, SOFT, NVG_ALIGN_RIGHT, 0.4f);
		(void) iw;
		nvgSave(vg);
		nvgIntersectScissor(vg, 0, 0, msg.empty() ? box.size.x * 0.66f : box.size.x, box.size.y);
		gui::text(vg, f, x0(), mm2px(3.1f), msg.empty() ? name : msg, 6.6f, msg.empty() ? CREAM : ZONE[1], NVG_ALIGN_LEFT, 0.4f);
		nvgRestore(vg);

		int lo, n;
		range(lo, n);
		int note[Player::VOICES], slice[Player::VOICES];
		for (int i = 0; i < Player::VOICES; i++) {
			note[i] = module ? (int) module->shownNote[i] : -1;
			slice[i] = module ? (int) module->shownSlice[i] : -1;
			if (!k || slice[i] >= (int) k->slices.size())
				note[i] = slice[i] = -1;
		}
		// the sample
		if (k) {
			float cw = w() / COLUMNS, mid = waveY() + waveH() / 2;
			for (int a = 0; a < COLUMNS;) { // the slices' fields
				int b = a, s = k->colSlice[a];
				while (b < COLUMNS && k->colSlice[b] == s)
					b++;
				if (s >= 0) {
					bool on = false;
					for (int x : slice)
						on = on || x == s;
					NVGcolor c = k->slices[s].note >= 0 ? zone(k->slices[s].note, lo, n) : nvgRGB(0x6d, 0x6c, 0x6a);
					c.a = on ? 0.75f : 0.28f;
					rect(vg, x0() + a * cw + 0.3f, waveY(), std::max(0.6f, (b - a) * cw - 0.6f), waveH(), 0.8f, c);
				}
				a = b;
			}
			for (int z = 0; z < 4; z++) { // the wave, one path per colour
				nvgBeginPath(vg);
				for (int c = 0; c < COLUMNS; c++) {
					int s = k->colSlice[c], nt = s >= 0 ? k->slices[s].note : -1;
					if ((nt >= 0 ? clamp((nt - lo) * 3 / n, 0, 2) : 3) != z)
						continue;
					float h = std::max(0.3f, k->colPeak[c] * waveH() * 0.46f), x = x0() + (c + 0.5f) * cw;
					nvgMoveTo(vg, x, mid - h);
					nvgLineTo(vg, x, mid + h);
				}
				nvgStrokeColor(vg, z < 3 ? ZONE[z] : nvgRGB(0x6d, 0x6c, 0x6a));
				nvgStrokeWidth(vg, cw * 0.62f);
				nvgStroke(vg);
			}
		}
		// the keys and what lies on them
		float kw = w() / n, top = keyY() + keyH() + mm2px(0.8f), room = box.size.y - mm2px(0.8f) - top;
		size_t most = 4;
		if (k)
			for (int i = lo; i < lo + n && i < 128; i++)
				most = std::max(most, k->key[i].size());
		int rows = (int) std::min<size_t>(most, 8);
		float rh = room / rows;
		int reach = module ? (int) std::round(module->params[Mosaik::TRANSP_PARAM].getValue()) : 4;
		for (int i = 0; i < n; i++) {
			int nt = lo + i;
			if (nt > 127)
				break;
			float x = x0() + i * kw;
			static const bool BLACK[12] = {false, true, false, true, false, false, true, false, true, false, true, false};
			bool black = BLACK[nt % 12], on = false;
			for (int a : note)
				on = on || a == nt;
			NVGcolor z = zone(nt, lo, n);
			rect(vg, x + 0.4f, keyY(), kw - 0.8f, keyH(), 1.4f, on ? z : black ? nvgRGB(0x12, 0x12, 0x12) : CREAM);
			if (black && !on) {
				nvgStrokeColor(vg, nvgRGB(0x55, 0x55, 0x55));
				nvgStrokeWidth(vg, 0.5f);
				nvgStroke(vg);
			}
			if (nt % 12 == 0)
				gui::text(vg, f, x + kw / 2, keyY() + keyH() - 2.2f, string::f("C%d", nt / 12 - 1), std::min(6.2f, kw * 0.62f), INK, NVG_ALIGN_CENTER, 0.f);
			if (!k)
				continue;
			const std::vector<int>& l = k->key[nt];
			for (int r = 0; r < rows && r < (int) l.size(); r++) {
				bool lit = false;
				for (int s : slice)
					lit = lit || s == l[r] || (r == rows - 1 && s >= 0 && std::find(l.begin() + r, l.end(), s) != l.end());
				NVGcolor c = z;
				c.a = lit ? 1.f : 0.5f;
				rect(vg, x + 0.6f, top + r * rh + 0.3f, kw - 1.2f, rh - 0.7f, 0.9f, c);
				if (lit) {
					nvgStrokeColor(vg, WHITE);
					nvgStrokeWidth(vg, 0.9f);
					nvgStroke(vg);
				}
			}
			if (l.empty() && k->used) { // a neighbour within MAX TRANSP: played retuned (dashed)
				bool near = false;
				for (int d = 1; d <= reach && !near; d++)
					near = (nt - d >= 0 && !k->key[nt - d].empty()) || (nt + d < 128 && !k->key[nt + d].empty());
				if (near) {
					NVGcolor c = z;
					c.a = 0.8f;
					nvgBeginPath(vg);
					float a = x + 1.f, b = x + kw - 1.f, y1 = top + 0.8f, y2 = top + std::min(rh, mm2px(2.2f)) - 0.8f;
					for (float q = a; q < b; q += 3.2f)
						for (float y : {y1, y2}) {
							nvgMoveTo(vg, q, y);
							nvgLineTo(vg, std::min(b, q + 1.8f), y);
						}
					for (float q : {a, b}) {
						nvgMoveTo(vg, q, y1 + 1.2f);
						nvgLineTo(vg, q, y2 - 1.2f);
					}
					nvgStrokeColor(vg, c);
					nvgStrokeWidth(vg, 0.7f);
					nvgStroke(vg);
				}
			}
		}
		// from the slice to its key
		if (k)
			for (int i = 0; i < Player::VOICES; i++) {
				if (note[i] < lo || note[i] >= lo + n || slice[i] < 0)
					continue;
				const Slice& s = k->slices[slice[i]];
				float fr = (float) k->an->audio->frames(), xa = x0() + w() * (0.5f * (s.a + s.b) / fr), xb = x0() + (note[i] - lo + 0.5f) * kw;
				float ya = waveY() + waveH(), yb = keyY(), d = (yb - ya) * 0.6f;
				nvgBeginPath(vg);
				nvgMoveTo(vg, xa, ya);
				nvgBezierTo(vg, xa, ya + d, xb, yb - d, xb, yb);
				nvgStrokeColor(vg, zone(note[i], lo, n));
				nvgStrokeWidth(vg, 1.2f);
				nvgStroke(vg);
			}
		// the envelope, while its knobs turn
		if (module && system::getTime() - envAt < 1.2) {
			float ew = mm2px(46.f), eh = mm2px(15.f), ex = box.size.x / 2 - ew / 2, ey = mm2px(8.f);
			rect(vg, ex, ey, ew, eh, 3.f, nvgRGBA(0x07, 0x08, 0x0a, 0xf0));
			nvgStrokeColor(vg, ZONE[1]);
			nvgStrokeWidth(vg, 0.7f);
			nvgStroke(vg);
			bool hold = module->params[Mosaik::MODE_PARAM].getValue() > 0.5f;
			float x = ex + mm2px(2.f), b = ey + eh - mm2px(2.f), h = eh - mm2px(4.f), u = (ew - mm2px(4.f)) / 4.f;
			float s = hold ? env[2] : 0.f, dx = u * (0.05f + 0.95f * env[1]);
			nvgBeginPath(vg);
			nvgMoveTo(vg, x, b);
			nvgLineTo(vg, x += u * env[0], b - h);
			if (!hold && env[1] > 0.985f)
				nvgLineTo(vg, ex + ew - mm2px(2.f), b - h);
			else {
				nvgQuadTo(vg, x + dx * 0.3f, b - h * s, x + dx, b - h * s);
				x += dx;
				if (hold) {
					nvgLineTo(vg, x += u * 0.8f, b - h * s);
					float rx = u * (0.05f + 0.95f * env[3]);
					nvgQuadTo(vg, x + rx * 0.3f, b, x + rx, b);
				}
			}
			nvgStrokeWidth(vg, 1.5f);
			nvgStroke(vg);
		}
		nvgRestore(vg);
	}
};

struct MosaikWidget : ModuleWidget {
	MosaikWidget(Mosaik* module) {
		using M = Mosaik;
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Mosaik.svg")));
		follow::addStrip(this, module, {P(L::VOCT), P(L::GATE), P(L::VEL)});
		Display* d = new Display;
		d->module = module;
		place(d, L::SCREEN);
		addChild(d);
		genra_presets::PresetField* pf = createWidget<genra_presets::PresetField>(Vec());
		place(pf, L::PRESETF);
		pf->bank = module ? &module->bank : nullptr;
		pf->module = module;
		pf->paramId = M::PRESETSEL_PARAM;
		pf->accent = CYAN;
		pf->sample = PRESETS[0].name;
		addChild(pf);
		auto field = [&](const float* r, int id, const char* const* names, int n, const char* label, bool stem) {
			Field* w = createParam<Field>(Vec(), module, id);
			place(w, r);
			w->names = names, w->n = n, w->label = label, w->stem = stem;
			addParam(w);
		};
		field(L::SOURCE, M::SOURCE_PARAM, SOURCE_NAMES, NUM_SOURCES, "SOURCE", false);
		field(L::STEM, M::STEM_PARAM, STEM_NAMES, NUM_STEMS, "STEM", true);
		auto tabs = [&](const float* r, int id, const char* a, const char* b, int sample) {
			Tabs* w = createParam<Tabs>(Vec(), module, id);
			place(w, r);
			w->names[0] = a, w->names[1] = b, w->sample = sample;
			addParam(w);
		};
		tabs(L::VOICE, M::VOICE_PARAM, "MONO", "POLY", 1);
		tabs(L::MODE, M::MODE_PARAM, "SHOT", "HOLD", 0);
		addParam(createParamCentered<Key>(P(L::LOAD), module, M::LOAD_PARAM));
		addParam(createParamCentered<Key>(P(L::FOLDER), module, M::FOLDER_PARAM));
		addParam(createParamCentered<GLargeKnob>(P(L::VARIETY), module, M::VARIETY_PARAM));
		addParam(createParamCentered<GKnob>(P(L::TRANSP), module, M::TRANSP_PARAM));
		addParam(createParamCentered<GSmallKnob>(P(L::OCT), module, M::OCT_PARAM));
		addParam(createParamCentered<GSmallKnob>(P(L::SLICE), module, M::SLICE_PARAM));
		addParam(createParamCentered<GSmallKnob>(P(L::ATK), module, M::ATK_PARAM));
		addParam(createParamCentered<GSmallKnob>(P(L::DEC), module, M::DEC_PARAM));
		addParam(createParamCentered<GSmallKnob>(P(L::SUS), module, M::SUS_PARAM));
		addParam(createParamCentered<GSmallKnob>(P(L::REL), module, M::REL_PARAM));
		addParam(createParamCentered<GSmallKnob>(P(L::TUNE), module, M::TUNE_PARAM));
		addParam(createParamCentered<GSmallKnob>(P(L::LEVEL), module, M::LEVEL_PARAM));
		Veil* v = new Veil;
		v->module = module;
		v->box.pos = mm2px(Vec(L::SUS[0] - 6.8f, L::SUS[1] - 5.3f));
		v->box.size = mm2px(Vec(L::REL[0] - L::SUS[0] + 13.6f, 13.8f));
		addChild(v);
		const float* ins[M::NUM_INPUTS] = {L::VOCT, L::GATE, L::VEL, L::VAR_IN, L::TRANSP_IN, L::SLICE_IN, L::TUNE_IN, L::ATK_IN, L::DEC_IN,
		                                   L::SUS_IN, L::REL_IN};
		for (int i = 0; i < M::NUM_INPUTS; i++)
			addInput(createInputCentered<PJ301MPort>(P(ins[i]), module, i));
		addOutput(createOutputCentered<PJ301MPort>(P(L::OUT_L), module, M::L_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(P(L::OUT_R), module, M::R_OUTPUT));
	}
	void step() override {
		if (Mosaik* m = dynamic_cast<Mosaik*>(module))
			m->uiStep();
		ModuleWidget::step();
	}
	void onPathDrop(const PathDropEvent& e) override {
		Mosaik* m = dynamic_cast<Mosaik*>(module);
		if (m && !e.paths.empty()) {
			std::vector<std::string> f;
			for (const std::string& p : e.paths) {
				if (system::isDirectory(p)) {
					m->loadFolder(p);
					e.consume(this);
					return;
				}
				if (isAudioFile(p))
					f.push_back(p);
			}
			if (!f.empty()) {
				m->loadFiles(f);
				e.consume(this);
				return;
			}
		}
		ModuleWidget::onPathDrop(e);
	}
	void appendContextMenu(Menu* menu) override {
		Mosaik* m = dynamic_cast<Mosaik*>(module);
		if (!m)
			return;
		m->fol.appendMenu(menu, m);
		menu->addChild(new MenuSeparator);
		genra_presets::appendMenu(menu, &m->bank);
		menu->addChild(new MenuSeparator);
		menu->addChild(createMenuItem("Load a file …", "", [=]() { m->chooseFile(); }));
		menu->addChild(createMenuItem("Load a folder …", "", [=]() { m->chooseFolder(); }));
		menu->addChild(createMenuLabel("Or drop files (WAV, MP3, FLAC) or a folder on MOSAIK"));
		menu->addChild(createMenuLabel("Click a key or a slice in the display to hear it"));
	}
};

} // namespace mosaik

Model* modelMosaik = genraModel<mosaik::Mosaik, mosaik::MosaikWidget>("Mosaik");
