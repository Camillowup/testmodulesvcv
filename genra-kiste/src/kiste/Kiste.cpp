// SPDX-License-Identifier: GPL-3.0-only
// KISTE – the crate digger of GENRA Test (15 Dec 2026, after the plugin DIG by Ramzoid): NEXT pulls a record from the
// Internet Archive or the own music folder (GENRE, DECADE, RARE; nothing found: the filter opens), KISTE finds a loop of
// 1, 2 or 4 bars (FIND: GROOVE / BREAK / MUSIC / ANY; LOOP: the next place in the same record) and plays it in time:
// following GENRA CHOP / TECHNO (right-click › Follow GENRA: tempo, BARS, start/stop), else the CLOCK input (16ths),
// else at the record's own tempo. SYNC: STRETCH / REPITCH / SLICE / FREE. The record's KICK / SNARE / HAT as triggers
// out and as one-shots in, the DJ isolator with kills, VINYL. Approved sketch: Project-2501/entwuerfe/kiste (Entwurf 6).
#include "../../genra/core/Family.hpp"
#include "../../genra/Follow.hpp"
#include "../../genra/ui/GenraUI.hpp"
#include "../../genra/ui/Look.hpp"
#include "KisteDsp.hpp"
#include "KisteSource.hpp"
#include "KisteLayout.hpp"
#include <osdialog.h>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>

namespace kiste {

namespace L = klayout;
namespace gui = genra_ui;

static const NVGcolor ACC = nvgRGB(0x2e, 0xc4, 0xb6);
static const NVGcolor SCREEN = nvgRGB(0x07, 0x08, 0x0a);

static const char* const FIND_NAMES[NUM_FIND] = {"GROOVE", "BREAK", "MUSIC", "ANY"};
enum Sync { S_STRETCH, S_REPITCH, S_SLICE, S_FREE, NUM_SYNC };
static const char* const SYNC_NAMES[NUM_SYNC] = {"STRETCH", "REPITCH", "SLICE", "FREE"};
static const char* const BARS_NAMES[4] = {"FOLLOW", "1 BAR", "2 BARS", "4 BARS"};
static const char* const SOURCE_NAMES[3] = {"ARCHIVE", "LOCAL", "BOTH"};

// the search presets in the header field: genre, decade, FIND
struct Preset {
	const char* name;
	int genre, decade, find;
};
static const Preset PRESETS[] = {
    {"SOUL 70S", G_SOUL, 9, F_GROOVE},     {"FUNK 70S", G_FUNK, 9, F_BREAK},     {"SOUL 60S", G_SOUL, 8, F_GROOVE},
    {"JAZZ 50S", G_JAZZ, 7, F_GROOVE},     {"JAZZ 60S", G_JAZZ, 8, F_MUSIC},     {"SWING 40S", G_JAZZ, 6, F_GROOVE},
    {"BLUES 50S", G_BLUES, 7, F_MUSIC},    {"GOSPEL 60S", G_GOSPEL, 8, F_MUSIC}, {"R&B 50S", G_RNB, 7, F_GROOVE},
    {"LATIN 70S", G_LATIN, 9, F_GROOVE},   {"REGGAE 70S", G_REGGAE, 9, F_GROOVE}, {"DISCO 70S", G_DISCO, 9, F_BREAK},
    {"AFRO 70S", G_AFRO, 9, F_GROOVE},     {"78 RPM DUST", G_ALL, 4, F_MUSIC},   {"ANY BREAK", G_ALL, 0, F_BREAK},
    {"ANYTHING", G_ALL, 0, F_ANY},
};
static const int NUM_PRESETS = sizeof(PRESETS) / sizeof(PRESETS[0]);

static std::string settingsPath() { return asset::user("GenraKiste/settings.json"); }

// ------------------------------------------------------------------------------------------------ a record, a loop
struct Rec {
	Meta meta;
	Audio audio;
	Analysis an;
	std::vector<float> overview; // 240 peaks of the whole record (display)
	int loosen = 0;
};

/** What the audio thread plays: built by the worker, never changed after it is handed over. */
struct Play {
	std::shared_ptr<Rec> rec;
	Loop loop;
	Hits hits;
	OneShot shots[NUM_DRUMS];
	Audio stretched;        // STRETCH (and REPITCH with PITCH): the loop at the tempo `forBpm`, transposed `forSemis`
	float forBpm = 0.f, forSemis = 0.f, forStart = 0.f;
	int find = 0, placeIdx = 0, placeCount = 0;
	int sync = 0;
	std::vector<float> wave; // 160 peaks of the loop (display)
};

// one step back (BACK): a record and a place in it
struct Step {
	std::shared_ptr<Rec> rec;
	int find, bars, placeIdx;
};

struct Kiste : Module {
	enum ParamId {
		NEXT_PARAM, LOOP_PARAM, BACK_PARAM, KEEP_PARAM,
		FIND_PARAM,
		GENRE_PARAM, DECADE_PARAM, BARS_PARAM, SOURCE_PARAM,
		RARE_PARAM,
		SENS_PARAM, LKICK_PARAM, LSNARE_PARAM, LHAT_PARAM,
		EQLOW_PARAM, EQMID_PARAM, EQHIGH_PARAM,
		KLOW_PARAM, KMID_PARAM, KHIGH_PARAM,
		PITCH_PARAM, START_PARAM, DUST_PARAM, LEVEL_PARAM,
		SYNC_PARAM,
		PARAMS_LEN
	};
	enum InputId {
		GATE_INPUT, VEL_INPUT, CLOCK_INPUT, RESET_INPUT, RETRIG_INPUT,
		NEXT_INPUT, LOOP_INPUT, START_INPUT, PITCH_INPUT,
		KICK_INPUT, SNARE_INPUT, HAT_INPUT,
		KLOW_INPUT, KMID_INPUT, KHIGH_INPUT,
		INPUTS_LEN
	};
	enum OutputId { KICK_OUTPUT, SNARE_OUTPUT, HAT_OUTPUT, L_OUTPUT, R_OUTPUT, OUTPUTS_LEN };
	enum LightId { NEXT_LIGHT, LOOP_LIGHT, BACK_LIGHT, KEEP_LIGHT, KLOW_LIGHT, KMID_LIGHT, KHIGH_LIGHT, LIGHTS_LEN };

	// ---- settings (right-click)
	bool followOn = true;
	std::atomic<int64_t> genraId{-1};
	follow::Ref genra;
	int barsParamOf = -1;           // the followed module's BARS parameter (UI thread)
	std::atomic<int> genraBars{0};  // its BARS (1, 2, 4; 0: not known)
	std::atomic<bool> online{true};
	std::string localDir, keepDir;
	std::atomic<float> fadeMs{3.f};
	std::atomic<int> retrigQuant{0}; // 0 at once, 1 next beat, 2 next bar
	int presetIdx = 0;

	// ---- the worker
	std::thread worker;
	std::mutex wmx;
	std::condition_variable wcv;
	std::atomic<bool> quit{false}, cancel{false};
	std::atomic<int> reqNext{0}, reqLoop{0}, reqBack{0}, reqKeep{0};
	std::atomic<bool> wantRebuild{false}, wantRestretch{false};
	std::shared_ptr<Rec> cur, preload; // worker
	std::deque<Step> history;           // worker
	int curFind = 0, curBars = 0, curPlace = 0; // worker: what the current Play was built for
	std::atomic<float> sensUsed{0.5f};
	LocalIndex local;
	std::mt19937 rng{std::random_device{}()};

	// ---- what the display shows (UI thread reads under smx)
	std::mutex smx;
	std::string status = "PRESS NEXT";
	std::atomic<bool> digging{false};
	std::shared_ptr<Rec> shownRec;
	std::atomic<int> keptCount{0}, digCount{0};

	// ---- handing a Play to the audio thread
	std::atomic<Play*> pending{nullptr};
	std::atomic<Play*> retired[4];
	Play* play = nullptr;  // audio thread
	Play* fading = nullptr; // audio thread: the one before, fading out
	float fadeOut = 0.f;
	std::vector<std::shared_ptr<Play>> alive; // worker: owns every Play handed over until the audio thread retires it
	std::shared_ptr<Play> shownPlay;          // under smx: the newest one (the display)
	std::atomic<bool> preloadReady{false};
	std::atomic<int> placeNow{0};

	// ---- the audio thread
	dsp::SchmittTrigger btn[4], btnIn[2], clockT, resetT, retrigT, drumT[3];
	dsp::PulseGenerator outPulse[3];
	int clockCount = -1;
	double sinceClock = 1e9, clockPeriod = 0;
	double freePos = 0;   // 16ths, running without a clock
	double freeSrc = -1;  // FREE: the source position
	double retrigOff = 0; // 16ths
	int retrigPending = 0;
	double lastPos16 = -1;
	int lastStep = -1;
	float gateGain = 1.f;
	std::atomic<float> bpmNow{0.f};    // the tempo the loop plays at (0: the record's own)
	std::atomic<float> loopPhase{-1.f}; // 0..1 in the loop (display)
	std::atomic<bool> running{false};
	std::atomic<float> speedNow{1.f}; // the record's speed (display: the platter)
	Isolator iso;
	Vinyl vinyl;
	// SLICE: two voices for the crossfade at each 16th
	double sliceA = -1, sliceB = -1;
	float sliceFade = 1.f;

	Kiste() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configButton(NEXT_PARAM, "NEXT: a new record");
		configButton(LOOP_PARAM, "LOOP: another place in this record");
		configButton(BACK_PARAM, "BACK: one step back");
		configButton(KEEP_PARAM, "KEEP: save this record in the keep folder");
		configSwitch(FIND_PARAM, 0.f, NUM_FIND - 1, 0.f, "FIND", {"GROOVE (drums with music)", "BREAK (drums, little music)",
		                                                          "MUSIC (little or no drums)", "ANY (anywhere on the bar)"});
		std::vector<std::string> gn(GENRE_NAMES, GENRE_NAMES + NUM_GENRES), dn;
		for (int d = 0; d < NUM_DECADES; d++)
			dn.push_back(decadeName(d));
		configSwitch(GENRE_PARAM, 0.f, NUM_GENRES - 1, 0.f, "GENRE", gn);
		configSwitch(DECADE_PARAM, 0.f, NUM_DECADES - 1, 0.f, "DECADE", dn);
		configSwitch(BARS_PARAM, 0.f, 3.f, 0.f, "BARS", {"FOLLOW (GENRA's BARS; 2 without GENRA)", "1 bar", "2 bars", "4 bars"});
		configSwitch(SOURCE_PARAM, 0.f, 2.f, 0.f, "SOURCE", {"ARCHIVE (Internet Archive)", "LOCAL (your music folder)", "BOTH"});
		configParam(RARE_PARAM, 0.f, 1.f, 0.3f, "RARE (0: well known, 1: the deep end)", "%", 0.f, 100.f);
		configParam(SENS_PARAM, 0.f, 1.f, 0.5f, "SENS (drum detection)", "%", 0.f, 100.f);
		configParam(LKICK_PARAM, 0.f, 1.f, 0.8f, "KICK one-shot level", "%", 0.f, 100.f);
		configParam(LSNARE_PARAM, 0.f, 1.f, 0.8f, "SNARE one-shot level", "%", 0.f, 100.f);
		configParam(LHAT_PARAM, 0.f, 1.f, 0.8f, "HAT one-shot level", "%", 0.f, 100.f);
		configParam(EQLOW_PARAM, 0.f, 1.f, 0.5f, "LOW (left: gone, right: +6 dB)");
		configParam(EQMID_PARAM, 0.f, 1.f, 0.5f, "MID (left: gone, right: +6 dB)");
		configParam(EQHIGH_PARAM, 0.f, 1.f, 0.5f, "HIGH (left: gone, right: +6 dB)");
		configSwitch(KLOW_PARAM, 0.f, 1.f, 0.f, "KILL LOW", {"off", "killed"});
		configSwitch(KMID_PARAM, 0.f, 1.f, 0.f, "KILL MID", {"off", "killed"});
		configSwitch(KHIGH_PARAM, 0.f, 1.f, 0.f, "KILL HIGH", {"off", "killed"});
		configParam(PITCH_PARAM, -12.f, 12.f, 0.f, "PITCH", " semitones");
		paramQuantities[PITCH_PARAM]->snapEnabled = true;
		configParam(START_PARAM, -1.f, 1.f, 0.f, "START (fine, in beats)", " beats");
		configParam(DUST_PARAM, 0.f, 1.f, 0.f, "VINYL (crackle and hiss)", "%", 0.f, 100.f);
		configParam(LEVEL_PARAM, 0.f, 1.f, 0.707f, "LEVEL", " dB", -10.f, 40.f);
		configSwitch(SYNC_PARAM, 0.f, NUM_SYNC - 1, 0.f, "SYNC", {"STRETCH (tempo changes, pitch stays)",
		                                                          "REPITCH (like a record player: faster is higher)",
		                                                          "SLICE (each 16th starts in place, no stretching)",
		                                                          "FREE (the record's own tempo)"});
		for (int i : {FIND_PARAM, GENRE_PARAM, DECADE_PARAM, BARS_PARAM, SOURCE_PARAM, SYNC_PARAM, KLOW_PARAM, KMID_PARAM, KHIGH_PARAM})
			paramQuantities[i]->randomizeEnabled = false;
		configInput(GATE_INPUT, "Gate (the loop is heard while it is high; it keeps running in time)");
		configInput(VEL_INPUT, "Velocity (0..10 V: level)");
		configInput(CLOCK_INPUT, "Clock (16ths, as GENRA)");
		configInput(RESET_INPUT, "Reset");
		configInput(RETRIG_INPUT, "Retrigger (the loop starts again; right-click: at once / next beat / next bar)");
		configInput(NEXT_INPUT, "NEXT trigger");
		configInput(LOOP_INPUT, "LOOP trigger");
		configInput(START_INPUT, "START CV (±5 V: ±1 beat)");
		configInput(PITCH_INPUT, "PITCH CV (1 V/oct)");
		configInput(KICK_INPUT, "Plays the record's KICK");
		configInput(SNARE_INPUT, "Plays the record's SNARE");
		configInput(HAT_INPUT, "Plays the record's HAT");
		configInput(KLOW_INPUT, "KILL LOW gate");
		configInput(KMID_INPUT, "KILL MID gate");
		configInput(KHIGH_INPUT, "KILL HIGH gate");
		configOutput(KICK_OUTPUT, "KICK trigger (the record's kicks)");
		configOutput(SNARE_OUTPUT, "SNARE trigger (the record's snares)");
		configOutput(HAT_OUTPUT, "HAT trigger (the record's hats)");
		configOutput(L_OUTPUT, "Left");
		configOutput(R_OUTPUT, "Right");
		for (auto& r : retired)
			r.store(nullptr);
		loadSettings();
		worker = std::thread([this]() { work(); });
	}

	~Kiste() {
		quit = true;
		cancel = true;
		wcv.notify_all();
		// (a dig still running goes on alone and ends by itself: it only writes into its own job and the cache)
		if (worker.joinable())
			worker.join();
		if (preJob)
			preJob->cancel = true;
		local.halt();
		alive.clear(); // (the audio thread does not run any more)
	}

	void onRemove(const RemoveEvent& e) override { follow::gone(this); }

	// ---------------------------------------------------------------- settings
	void loadSettings() {
		json_error_t err;
		json_t* r = json_load_file(settingsPath().c_str(), 0, &err);
		if (!r) {
			if (system::isDirectory("D:/"))
				keepDir = "D:/Samples/KISTE";
			else
				keepDir = asset::user("GenraKiste/keep");
			return;
		}
		json_t* v;
		if ((v = json_object_get(r, "localDir")) && json_is_string(v))
			localDir = json_string_value(v);
		if ((v = json_object_get(r, "keepDir")) && json_is_string(v))
			keepDir = json_string_value(v);
		if ((v = json_object_get(r, "online")))
			online = json_is_true(v);
		json_decref(r);
		if (keepDir.empty())
			keepDir = system::isDirectory("D:/") ? "D:/Samples/KISTE" : asset::user("GenraKiste/keep");
	}
	void saveSettings() {
		system::createDirectories(system::getDirectory(settingsPath()));
		json_t* r = json_object();
		json_object_set_new(r, "localDir", json_string(localDir.c_str()));
		json_object_set_new(r, "keepDir", json_string(keepDir.c_str()));
		json_object_set_new(r, "online", json_boolean(online.load()));
		json_dump_file(r, settingsPath().c_str(), JSON_INDENT(2));
		json_decref(r);
	}

	json_t* dataToJson() override {
		json_t* r = json_object();
		json_object_set_new(r, "follow", json_boolean(followOn));
		json_object_set_new(r, "genraId", json_integer(genraId.load()));
		json_object_set_new(r, "fade", json_real(fadeMs.load()));
		json_object_set_new(r, "retrig", json_integer(retrigQuant.load()));
		json_object_set_new(r, "preset", json_integer(presetIdx));
		std::lock_guard<std::mutex> lk(smx);
		if (shownRec) {
			const Meta& m = shownRec->meta;
			json_object_set_new(r, "file", json_string(m.file.c_str()));
			json_object_set_new(r, "artist", json_string(m.artist.c_str()));
			json_object_set_new(r, "title", json_string(m.title.c_str()));
			json_object_set_new(r, "year", json_string(m.year.c_str()));
			json_object_set_new(r, "genre", json_string(m.genre.c_str()));
			json_object_set_new(r, "source", json_string(m.source.c_str()));
			json_object_set_new(r, "place", json_integer(placeNow.load()));
		}
		return r;
	}
	void dataFromJson(json_t* r) override {
		followOn = !json_is_false(json_object_get(r, "follow"));
		json_t* v;
		if ((v = json_object_get(r, "genraId")))
			genraId = json_integer_value(v);
		if ((v = json_object_get(r, "fade")))
			fadeMs = (float) json_number_value(v);
		if ((v = json_object_get(r, "retrig")))
			retrigQuant = (int) json_integer_value(v);
		if ((v = json_object_get(r, "preset")))
			presetIdx = clamp((int) json_integer_value(v), 0, NUM_PRESETS - 1);
		// the record of the patch: loaded again if it is still there
		auto str = [&](const char* k) {
			json_t* s = json_object_get(r, k);
			return json_is_string(s) ? std::string(json_string_value(s)) : std::string();
		};
		std::string file = str("file");
		if (!file.empty() && system::isFile(file)) {
			std::lock_guard<std::mutex> lk(wmx);
			restore.file = file, restore.artist = str("artist"), restore.title = str("title"), restore.year = str("year");
			restore.genre = str("genre"), restore.source = str("source");
			restorePlace = (int) json_integer_value(json_object_get(r, "place"));
			wcv.notify_all();
		}
	}
	Meta restore;
	int restorePlace = 0;

	// ---------------------------------------------------------------- what the knobs say (any thread)
	int barsWanted() {
		int b = (int) params[BARS_PARAM].getValue();
		if (b == 1)
			return 1;
		if (b == 2)
			return 2;
		if (b == 3)
			return 4;
		int g = genraBars.load();
		return g > 0 ? g : 2;
	}
	Query query() {
		Query q;
		q.genre = (int) params[GENRE_PARAM].getValue();
		q.decade = (int) params[DECADE_PARAM].getValue();
		q.rare = params[RARE_PARAM].getValue();
		return q;
	}
	float semis() {
		return params[PITCH_PARAM].getValue() + (inputs[PITCH_INPUT].isConnected() ? inputs[PITCH_INPUT].getVoltage() * 12.f : 0.f);
	}
	float startBeats() {
		float s = params[START_PARAM].getValue();
		if (inputs[START_INPUT].isConnected())
			s += inputs[START_INPUT].getVoltage() / 5.f;
		return clamp(s, -2.f, 2.f);
	}

	void setStatus(const std::string& s) {
		std::lock_guard<std::mutex> lk(smx);
		status = s;
	}

	// ---------------------------------------------------------------- the worker
	/** An archive search runs in a thread of its own (the network can take long; removing the module must not wait). */
	struct DigJob {
		Query q;
		uint32_t seed = 0;
		Meta meta;
		int loosen = 0;
		std::string err;
		bool ok = false;
		std::atomic<bool> done{false}, cancel{false};
	};
	static std::shared_ptr<DigJob> startDig(const Query& q, uint32_t seed) {
		std::shared_ptr<DigJob> j = std::make_shared<DigJob>();
		j->q = q, j->seed = seed;
		std::thread([j]() {
			std::mt19937 r(j->seed);
			j->ok = archiveDig(j->q, r, j->meta, j->loosen, j->err, j->cancel);
			j->done = true;
		}).detach();
		return j;
	}
	std::shared_ptr<DigJob> preJob; // worker: the next record being dug

	/** Where the next record comes from: true LOCAL, false ARCHIVE. */
	bool chooseLocal() {
		int src = (int) params[SOURCE_PARAM].getValue();
		if (src == 1)
			return true;
		if (src == 0)
			return false;
		return local.count.load() > 0 && std::uniform_int_distribution<int>(0, 1)(rng) == 0;
	}

	/** A record from the own folder (and the kept ones). */
	bool pickLocal(Meta& m, int& loosen, std::string& err) {
		Query q = query();
		std::string path;
		std::vector<std::string> kept;
		if (system::isDirectory(keepDir))
			for (const std::string& e : system::getEntries(keepDir))
				if (isAudioFile(e))
					kept.push_back(e);
		bool fromKept = !kept.empty() && std::uniform_int_distribution<int>(0, 9)(rng) == 0;
		bool ok = false;
		if (!fromKept && local.pick(q, rng, path, loosen))
			ok = true;
		else if (!kept.empty()) {
			path = kept[std::uniform_int_distribution<size_t>(0, kept.size() - 1)(rng)];
			ok = true;
			loosen = (q.genre || q.decade) ? 2 : 0;
		}
		if (!ok) {
			err = localDir.empty() ? "NO LOCAL FOLDER (RIGHT-CLICK)" : local.scanning.load() && !local.count.load() ? "SCANNING …" : "NO MATCH";
			return false;
		}
		m = Meta();
		m.file = path;
		m.source = "LOCAL";
		splitName(path, m.artist, m.title);
		int8_t g, d;
		classify(path, g, d);
		m.genre = g ? GENRE_NAMES[(int) g] : "";
		m.year = d ? decadeName(d) : "";
		return true;
	}

	/** Read and analyse a record (worker, 1–2 s). */
	std::shared_ptr<Rec> load(const Meta& m, int loosen, std::string& err) {
		std::shared_ptr<Rec> r = std::make_shared<Rec>();
		r->meta = m;
		r->loosen = loosen;
		std::string derr;
		if (!decodeFile(m.file, r->audio, derr)) {
			err = "CANNOT READ: " + derr;
			return nullptr;
		}
		analyse(r->audio, r->an);
		if (!r->an.ok) {
			err = "NO BEAT FOUND";
			return nullptr;
		}
		makeOverview(*r);
		return r;
	}

	/** Wait for a dig (NEXT pressed while it runs); false if the module goes. */
	bool waitDig(const std::shared_ptr<DigJob>& j) {
		while (!j->done.load()) {
			if (quit)
				return false;
			std::this_thread::sleep_for(std::chrono::milliseconds(30));
		}
		return true;
	}

	/** NEXT without a record ready: dig now (the display shows it). */
	std::shared_ptr<Rec> fetchNow() {
		bool loc = chooseLocal();
		for (int attempt = 0; attempt < 2; attempt++) {
			std::string err;
			Meta m;
			int loosen = 0;
			bool ok;
			if (loc)
				ok = pickLocal(m, loosen, err);
			else if (!online) {
				ok = false;
				err = "ONLINE SEARCH IS OFF";
			} else {
				setStatus("DIGGING …");
				std::shared_ptr<DigJob> j = preJob ? preJob : startDig(query(), rng());
				preJob.reset();
				if (!waitDig(j))
					return nullptr;
				ok = j->ok, m = j->meta, loosen = j->loosen, err = j->err;
			}
			if (ok) {
				setStatus("READING THE RECORD …");
				std::shared_ptr<Rec> r = load(m, loosen, err);
				if (r)
					return r;
			}
			setStatus(err);
			// BOTH: the other crate
			if ((int) params[SOURCE_PARAM].getValue() != 2)
				break;
			loc = !loc;
		}
		return nullptr;
	}

	/** In the background: the next record, so NEXT is quick (worker, a step at a time). */
	void preloadStep(double now) {
		if (preJob) {
			if (!preJob->done.load())
				return;
			std::shared_ptr<DigJob> j = preJob;
			preJob.reset();
			std::string err;
			if (j->ok && (preload = load(j->meta, j->loosen, err)))
				return;
			preloadFailedAt = now;
			return;
		}
		if (preload || now - preloadFailedAt < 20.0)
			return;
		if (chooseLocal()) {
			Meta m;
			int loosen = 0;
			std::string err;
			if (!pickLocal(m, loosen, err) || !(preload = load(m, loosen, err)))
				preloadFailedAt = now;
		} else if (online)
			preJob = startDig(query(), rng());
		else
			preloadFailedAt = now;
	}

	static void makeOverview(Rec& r) {
		const int N = 240;
		r.overview.assign(N, 0.f);
		size_t n = r.audio.frames();
		for (int i = 0; i < N; i++) {
			size_t a = n * i / N, b = n * (i + 1) / N;
			float m = 0;
			for (size_t k = a; k < b; k += 16)
				m = std::max(m, std::fabs(r.audio.L[k]));
			r.overview[i] = m;
		}
		float mx = *std::max_element(r.overview.begin(), r.overview.end()) + 1e-6f;
		for (float& v : r.overview)
			v /= mx;
	}

	/** Build what plays: the place `idx` of FIND in BARS of the record. */
	Play* build(const std::shared_ptr<Rec>& r, int find, int bars, int idx) {
		const auto& pl = r->an.places[barsIndex(bars)][find];
		if (pl.empty())
			return nullptr;
		idx = ((idx % (int) pl.size()) + (int) pl.size()) % (int) pl.size();
		Play* p = new Play;
		p->rec = r;
		if (!makeLoop(r->an, pl[idx].beat, bars, p->loop)) {
			delete p;
			return nullptr;
		}
		p->find = find, p->placeIdx = idx, p->placeCount = (int) pl.size();
		float sens = params[SENS_PARAM].getValue();
		sensUsed = sens;
		findHits(r->an, pl[idx].beat, bars, sens, p->hits);
		for (int d = 0; d < NUM_DRUMS; d++) {
			cutOneShot(r->audio, p->hits.best[d], d, p->shots[d].L, p->shots[d].R);
			p->shots[d].srcSr = r->audio.sr;
		}
		// the loop's picture
		const int N = 160;
		p->wave.assign(N, 0.f);
		for (int i = 0; i < N; i++) {
			double a = p->loop.srcAt(16.0 * bars * i / N, 0), b = p->loop.srcAt(16.0 * bars * (i + 1) / N, 0);
			float m = 0;
			for (long k = (long) a; k < (long) b; k += 4)
				if (k >= 0 && k < (long) r->audio.frames())
					m = std::max(m, std::fabs(r->audio.L[k]));
			p->wave[i] = m;
		}
		float mx = *std::max_element(p->wave.begin(), p->wave.end()) + 1e-6f;
		for (float& v : p->wave)
			v /= mx;
		stretchFor(p);
		return p;
	}

	/** STRETCH / REPITCH with PITCH: render the loop for the tempo playing now (worker). */
	void stretchFor(Play* p) {
		int sync = (int) params[SYNC_PARAM].getValue();
		p->sync = sync;
		float s = std::round(semis() * 10.f) / 10.f, st = std::round(startBeats() * 100.f) / 100.f;
		float bpm = bpmNow.load();
		const Rec& r = *p->rec;
		double nativeLen = p->loop.length();
		double outLen = bpm > 1.f ? 4.0 * p->loop.bars * 60.0 / bpm * r.audio.sr : nativeLen;
		bool need = sync == S_STRETCH ? (std::fabs(outLen / nativeLen - 1.0) > 0.002 || std::fabs(s) > 0.05f)
		                              : sync == S_REPITCH && std::fabs(s) > 0.05f;
		p->forBpm = bpm, p->forSemis = s, p->forStart = st;
		p->stretched = Audio();
		if (!need)
			return;
		double semisAll = s;
		if (sync == S_REPITCH) // the record player's pitch plus PITCH
			semisAll += 12.0 * std::log2(nativeLen / outLen);
		renderStretched(r.audio, p->loop, st, outLen, semisAll, p->stretched);
	}

	void forget(Play* p) {
		for (size_t i = 0; i < alive.size(); i++)
			if (alive[i].get() == p) {
				alive.erase(alive.begin() + i);
				return;
			}
	}
	void handOver(Play* p) {
		if (!p)
			return;
		std::shared_ptr<Play> sp(p);
		alive.push_back(sp);
		placeNow = p->placeIdx;
		{
			std::lock_guard<std::mutex> lk(smx);
			shownPlay = sp;
		}
		Play* old = pending.exchange(p);
		if (old) // never played
			forget(old);
	}

	void freeRetired() {
		for (auto& r : retired) {
			Play* p = r.exchange(nullptr);
			if (p)
				forget(p);
		}
	}

	void showRec(const std::shared_ptr<Rec>& r) {
		std::lock_guard<std::mutex> lk(smx);
		shownRec = r;
		status = r ? loosenText(r->loosen) : "";
	}

	void work() {
		if (!localDir.empty())
			local.start(localDir, false);
		double lastStretchCheck = 0;
		while (!quit) {
			{
				std::unique_lock<std::mutex> lk(wmx);
				wcv.wait_for(lk, std::chrono::milliseconds(30));
			}
			if (quit)
				break;
			freeRetired();
			int find = (int) params[FIND_PARAM].getValue();
			int bars = barsWanted();
			// the record of the patch
			Meta rs;
			{
				std::lock_guard<std::mutex> lk(wmx);
				rs = restore;
				restore = Meta();
			}
			if (!rs.file.empty()) {
				std::shared_ptr<Rec> r = std::make_shared<Rec>();
				r->meta = rs;
				std::string err;
				if (decodeFile(rs.file, r->audio, err)) {
					analyse(r->audio, r->an);
					if (r->an.ok) {
						makeOverview(*r);
						cur = r;
						curFind = find, curBars = bars, curPlace = restorePlace;
						handOver(build(cur, find, bars, curPlace));
						showRec(cur);
					}
				}
			}
			if (reqNext.exchange(0)) {
				digging = true;
				std::shared_ptr<Rec> r;
				if (preload)
					r = preload, preload.reset();
				else
					r = fetchNow();
				if (r) {
					if (cur)
						pushHistory();
					cur = r;
					curFind = find, curBars = bars, curPlace = 0;
					Play* p = build(cur, find, bars, 0);
					if (p) {
						handOver(p);
						digCount++;
						showRec(cur);
					} else
						setStatus("NO LOOP FOUND · NEXT");
				}
				digging = false;
			}
			if (reqLoop.exchange(0) && cur) {
				pushHistory();
				curPlace++;
				curFind = find, curBars = bars;
				handOver(build(cur, find, bars, curPlace));
			}
			if (reqBack.exchange(0) && !history.empty()) {
				Step s = history.back();
				history.pop_back();
				cur = s.rec;
				curFind = s.find, curBars = s.bars, curPlace = s.placeIdx;
				handOver(build(cur, s.find, s.bars, s.placeIdx));
				showRec(cur);
			}
			if (reqKeep.exchange(0) && cur)
				keep(*cur);
			// FIND or BARS changed: the same record, the best place for it (BARS: the same start)
			if (cur && (find != curFind || bars != curBars)) {
				int idx = 0;
				if (find == curFind) { // only BARS: the place nearest to the one playing
					const auto& now = cur->an.places[barsIndex(curBars)][curFind];
					const auto& pl = cur->an.places[barsIndex(bars)][find];
					if (!now.empty() && !pl.empty()) {
						int beat = now[((curPlace % (int) now.size()) + (int) now.size()) % (int) now.size()].beat;
						int best = 1 << 30;
						for (int i = 0; i < (int) pl.size(); i++)
							if (std::abs(pl[i].beat - beat) < best)
								best = std::abs(pl[i].beat - beat), idx = i;
					}
				}
				curFind = find, curBars = bars, curPlace = idx;
				handOver(build(cur, find, bars, idx));
			}
			// SENS, tempo, PITCH, START or SYNC changed: build again (no more than every 300 ms)
			double now = system::getTime();
			Play* sp = alive.empty() ? nullptr : alive.back().get();
			if (cur && sp && now - lastStretchCheck > 0.3) {
				lastStretchCheck = now;
				int sync = (int) params[SYNC_PARAM].getValue();
				float s = std::round(semis() * 10.f) / 10.f, st = std::round(startBeats() * 100.f) / 100.f;
				float bpm = bpmNow.load();
				bool tempoMoved = (sp->forBpm <= 0.f) != (bpm <= 0.f) || (bpm > 0 && std::fabs(bpm / sp->forBpm - 1.f) > 0.003f);
				bool stretchy = sync == S_STRETCH || (sync == S_REPITCH && std::fabs(s) > 0.05f);
				bool rebuild = std::fabs(params[SENS_PARAM].getValue() - sensUsed.load()) > 0.02f || sync != sp->sync ||
				               (stretchy && (tempoMoved || std::fabs(s - sp->forSemis) > 0.05f || std::fabs(st - sp->forStart) > 0.005f));
				if (rebuild)
					handOver(build(cur, curFind, curBars, curPlace));
			}
			// the next record, ready for NEXT (after a failure: again in 20 s)
			if (cur && !reqNext.load() && !quit) {
				preloadStep(now);
				// the cache: only what is needed
				if (now - lastTrim > 30.0) {
					lastTrim = now;
					std::set<std::string> inUse;
					for (const Step& s : history)
						inUse.insert(s.rec->meta.file);
					inUse.insert(cur->meta.file);
					if (preload)
						inUse.insert(preload->meta.file);
					trimCache(40, inUse);
				}
			}
			if (preloadQuery != queryKey()) { // the search changed: dig again
				preload.reset();
				if (preJob)
					preJob->cancel = true, preJob.reset();
			}
			if (preloadQuery != queryKey())
				preloadFailedAt = -100;
			preloadQuery = queryKey();
			preloadReady = (bool) preload;
		}
	}
	double preloadFailedAt = -100, lastTrim = 0;
	std::string preloadQuery;
	std::string queryKey() {
		return string::f("%d/%d/%d/%.1f", (int) params[GENRE_PARAM].getValue(), (int) params[DECADE_PARAM].getValue(),
		                 (int) params[SOURCE_PARAM].getValue(), params[RARE_PARAM].getValue());
	}

	void pushHistory() {
		history.push_back({cur, curFind, curBars, curPlace});
		while (history.size() > 30)
			history.pop_front();
	}

	void keep(const Rec& r) {
		system::createDirectories(keepDir);
		std::string name = safeName((r.meta.artist.empty() ? "" : r.meta.artist + " - ") + r.meta.title +
		                            (r.meta.year.empty() ? "" : " (" + r.meta.year + ")"));
		std::string dst = system::join(keepDir, name + system::getExtension(r.meta.file));
		if (system::isFile(dst) || system::copy(r.meta.file, dst)) {
			keptCount++;
			setStatus("KEPT · " + name);
		} else
			setStatus("KEEP FAILED");
	}

	// ---------------------------------------------------------------- the UI thread
	float findT = 0.f;
	void uiStep(float dt) {
		findT -= dt;
		if (findT > 0.f)
			return;
		findT = 0.5f;
		Module* want = nullptr;
		if (followOn) {
			int64_t id = genraId.load();
			if (id >= 0) {
				Module* m = APP->engine->getModule(id);
				if (follow::isSource(m))
					want = m;
			}
			if (!want)
				for (int64_t mid : APP->engine->getModuleIds()) {
					Module* m = APP->engine->getModule(mid);
					if (follow::isGenraChop(m) || follow::isGenraTechno(m) || follow::isGenra(m)) {
						want = m;
						break;
					}
				}
		}
		if (want != genra.to.load()) {
			follow::point(genra, this, want);
			barsParamOf = -1;
		}
		// the followed module's BARS (GENRA CHOP and GENRA TECHNO: "Pattern length (BARS)")
		int gb = 0;
		if (want) {
			if (barsParamOf < 0 || barsParamOf >= (int) want->paramQuantities.size())
				for (int i = 0; i < (int) want->paramQuantities.size(); i++)
					if (want->paramQuantities[i] && want->paramQuantities[i]->name == "Pattern length (BARS)")
						barsParamOf = i;
			if (barsParamOf >= 0 && barsParamOf < (int) want->params.size()) {
				float v = want->params[barsParamOf].getValue();
				gb = v < 0.25f ? 1 : v < 0.75f ? 2 : 4;
			}
		}
		genraBars = gb;
		wcv.notify_all();
	}

	void choosePreset(int i) {
		presetIdx = clamp(i, 0, NUM_PRESETS - 1);
		const Preset& p = PRESETS[presetIdx];
		params[GENRE_PARAM].setValue((float) p.genre);
		params[DECADE_PARAM].setValue((float) p.decade);
		params[FIND_PARAM].setValue((float) p.find);
	}

	// ---------------------------------------------------------------- the audio thread
	void process(const ProcessArgs& args) override {
		const float sr = args.sampleRate;
		// ---- buttons and triggers
		const int bIds[4] = {NEXT_PARAM, LOOP_PARAM, BACK_PARAM, KEEP_PARAM};
		bool pressed[4];
		for (int i = 0; i < 4; i++)
			pressed[i] = btn[i].process(params[bIds[i]].getValue());
		if (btnIn[0].process(inputs[NEXT_INPUT].getVoltage(), 0.1f, 1.f))
			pressed[0] = true;
		if (btnIn[1].process(inputs[LOOP_INPUT].getVoltage(), 0.1f, 1.f))
			pressed[1] = true;
		if (pressed[0])
			reqNext = 1, cancel = false;
		if (pressed[1])
			reqLoop = 1;
		if (pressed[2])
			reqBack = 1;
		if (pressed[3])
			reqKeep = 1;
		if (pressed[0] || pressed[1] || pressed[2] || pressed[3])
			wcv.notify_all();

		// ---- a new Play: at the next beat (at once if nothing plays or nothing runs)
		Play* np = pending.load();
		// ---- the time: GENRA, the clock, or free
		double pos16 = -1;
		float bpm = 0.f;
		bool run = false;
		Module* g = followOn ? genra.to.load() : nullptr;
		genralink::SongPub* song = g ? genra.genra.song : nullptr;
		if (song) {
			float p = song->pos.load(std::memory_order_relaxed);
			bpm = follow::genraBpm(genra, sr);
			if (p >= 0.f)
				pos16 = p, run = true;
		}
		if (!song && inputs[CLOCK_INPUT].isConnected()) {
			sinceClock += 1;
			if (resetT.process(inputs[RESET_INPUT].getVoltage(), 0.1f, 1.f))
				clockCount = -1;
			if (clockT.process(inputs[CLOCK_INPUT].getVoltage(), 0.1f, 1.f)) {
				if (sinceClock < sr * 2)
					clockPeriod = clockPeriod > 0 ? clockPeriod * 0.5 + sinceClock * 0.5 : sinceClock;
				sinceClock = 0;
				clockCount++;
			}
			if (clockPeriod > 0 && sinceClock < std::max(clockPeriod * 2.5, (double) sr * 0.3) && clockCount >= 0) {
				run = true;
				pos16 = clockCount + std::min(0.999, sinceClock / clockPeriod);
				bpm = (float) (60.0 * sr / (clockPeriod * 4.0));
			}
		}
		Play* p = play;
		if (!song && !inputs[CLOCK_INPUT].isConnected()) {
			// no clock: the record's own tempo
			float nb = p && p->rec ? p->rec->an.bpm : 100.f;
			freePos += nb / 60.f * 4.f / sr;
			pos16 = freePos;
			run = true;
			bpm = 0.f; // = the record's own
		}
		running = run;
		bpmNow = bpm;
		// a new Play
		if (np) {
			bool now = !p || !run || lastPos16 < 0 || std::floor(pos16 / 4.0) != std::floor(lastPos16 / 4.0);
			if (now) {
				np = pending.exchange(nullptr);
				if (np) {
					for (auto& s : shot)
						s = nullptr; // the one-shots belong to the Play before
					if (fading)
						retire(fading);
					fading = p;
					fadeOut = 1.f;
					play = p = np;
					sliceA = sliceB = -1;
					if (fading && fading->rec != p->rec)
						freeSrc = -1;
				}
			}
		}
		// RETRIG
		if (retrigT.process(inputs[RETRIG_INPUT].getVoltage(), 0.1f, 1.f))
			retrigPending = 1;
		if (retrigPending && pos16 >= 0) {
			int q = retrigQuant.load();
			bool at = q == 0 || (q == 1 && std::floor(pos16 / 4.0) != std::floor(lastPos16 / 4.0)) ||
			          (q == 2 && std::floor(pos16 / 16.0) != std::floor(lastPos16 / 16.0));
			if (at) {
				retrigOff = q == 0 ? pos16 : q == 1 ? std::floor(pos16 / 4.0) * 4.0 : std::floor(pos16 / 16.0) * 16.0;
				retrigPending = 0;
				freeSrc = -1;
				sliceA = sliceB = -1;
			}
		}
		// ---- the gate (heard or not; the loop runs on)
		bool heard = !inputs[GATE_INPUT].isConnected() || inputs[GATE_INPUT].getVoltage() >= 1.f;
		gateGain += ((heard ? 1.f : 0.f) - gateGain) * (1.f - std::exp(-1.f / (0.003f * sr)));
		// ---- the loop
		float outL = 0.f, outR = 0.f;
		if (p && run) {
			renderPlay(p, pos16, sr, outL, outR, true);
			if (fading && fadeOut > 0.f) {
				float fl = 0, fr = 0;
				renderPlay(fading, pos16, sr, fl, fr, false);
				outL = outL * (1.f - fadeOut) + fl * fadeOut;
				outR = outR * (1.f - fadeOut) + fr * fadeOut;
			}
			// the drums of the record: triggers
			int bars = p->loop.bars;
			double ph = std::fmod(pos16 - retrigOff, 16.0 * bars);
			if (ph < 0)
				ph += 16.0 * bars;
			int st = (int) ph;
			if (st != lastStep && st < (int) p->hits.steps.size()) {
				for (int d = 0; d < NUM_DRUMS; d++)
					if (p->hits.steps[st] >> d & 1)
						outPulse[d].trigger(1e-3f);
			}
			lastStep = st;
			loopPhase = (float) (ph / (16.0 * bars));
		} else {
			lastStep = -1;
			if (!p)
				loopPhase = -1.f;
		}
		if (fadeOut > 0.f) {
			fadeOut -= 1.f / (0.012f * sr);
			if (fadeOut <= 0.f) {
				fadeOut = 0.f;
				if (fading)
					retire(fading), fading = nullptr;
			}
		}
		lastPos16 = pos16;
		float vel = inputs[VEL_INPUT].isConnected() ? clamp(inputs[VEL_INPUT].getVoltage() / 10.f, 0.f, 1.f) : 1.f;
		outL *= gateGain * vel, outR *= gateGain * vel;
		// ---- the isolator
		iso.setup(sr);
		const int kp[3] = {KLOW_PARAM, KMID_PARAM, KHIGH_PARAM}, ki[3] = {KLOW_INPUT, KMID_INPUT, KHIGH_INPUT};
		const int eq[3] = {EQLOW_PARAM, EQMID_PARAM, EQHIGH_PARAM};
		float tg[3];
		for (int b = 0; b < 3; b++) {
			bool kill = params[kp[b]].getValue() > 0.5f || inputs[ki[b]].getVoltage() >= 1.f;
			tg[b] = kill ? 0.f : Isolator::gainOf(params[eq[b]].getValue());
			lights[KLOW_LIGHT + b].setBrightness(kill ? 1.f : 0.f);
		}
		iso.process(outL, outR, tg);
		// ---- the record's one-shots (after the isolator: killing the record's LOW keeps your kick)
		const int dIn[3] = {KICK_INPUT, SNARE_INPUT, HAT_INPUT}, dLv[3] = {LKICK_PARAM, LSNARE_PARAM, LHAT_PARAM};
		for (int d = 0; d < NUM_DRUMS; d++) {
			if (drumT[d].process(inputs[dIn[d]].getVoltage(), 0.1f, 1.f) && p)
				shot[d] = &p->shots[d], shotPos[d] = 0;
			if (shot[d] && shotPos[d] >= 0) {
				if (shot[d]->L.empty()) {
					shotPos[d] = -1;
					continue;
				}
				float gn = params[dLv[d]].getValue();
				gn *= gn * 1.5f;
				size_t n = shot[d]->L.size();
				if (shotPos[d] < n - 2) {
					outL += readAt(shot[d]->L, shotPos[d]) * gn;
					outR += readAt(shot[d]->R, shotPos[d]) * gn;
					shotPos[d] += shot[d]->srcSr / sr;
				} else
					shotPos[d] = -1;
			}
		}
		// ---- vinyl, level
		vinyl.setup(sr);
		vinyl.process(outL, outR, params[DUST_PARAM].getValue());
		float lv = params[LEVEL_PARAM].getValue();
		float gain = lv * lv * 2.f;
		outputs[L_OUTPUT].setVoltage(clamp(outL * gain * 5.f, -11.f, 11.f));
		outputs[R_OUTPUT].setVoltage(clamp(outR * gain * 5.f, -11.f, 11.f));
		for (int d = 0; d < NUM_DRUMS; d++)
			outputs[KICK_OUTPUT + d].setVoltage(outPulse[d].process(args.sampleTime) ? 10.f : 0.f);
		// ---- lights
		float dt = args.sampleTime;
		lights[NEXT_LIGHT].setBrightnessSmooth(digging ? 0.5f + 0.5f * std::sin(blink = std::fmod(blink + dt * 12.f, 6.2832f)) : pressed[0], dt);
		lights[LOOP_LIGHT].setBrightnessSmooth(pressed[1] ? 1.f : 0.f, dt * 0.2f);
		lights[BACK_LIGHT].setBrightnessSmooth(pressed[2] ? 1.f : 0.f, dt * 0.2f);
		lights[KEEP_LIGHT].setBrightnessSmooth(keptFlash > 0.f ? 1.f : 0.f, dt);
		if (pressed[3])
			keptFlash = 0.4f;
		keptFlash -= dt;
		speedNow = p && run ? (float) speedOf(p, bpm) : 0.f;
	}
	const OneShot* shot[NUM_DRUMS] = {nullptr, nullptr, nullptr};
	double shotPos[NUM_DRUMS] = {-1, -1, -1};
	float blink = 0.f, keptFlash = 0.f;

	double speedOf(Play* p, float bpm) {
		int sync = p->sync;
		if (sync == S_REPITCH && bpm > 0.f && p->rec)
			return bpm / std::max(1.f, p->rec->an.bpm);
		return 1.0;
	}

	void retire(Play* p) {
		if (!p)
			return;
		for (auto& r : retired) {
			Play* none = nullptr;
			if (r.compare_exchange_strong(none, p))
				return;
		}
		// all slots taken (cannot happen at the worker's pace): leak rather than free on the audio thread
	}

	/** One sample of a Play at the position pos16 (in 16ths). `main`: the one that keeps the SLICE / FREE state. */
	void renderPlay(Play* p, double pos16, float sr, float& outL, float& outR, bool main) {
		const Rec& r = *p->rec;
		const Audio& a = r.audio;
		int bars = p->loop.bars;
		double len16 = 16.0 * bars;
		double ph = std::fmod(pos16 - retrigOff, len16);
		if (ph < 0)
			ph += len16;
		float st = std::round(startBeats() * 100.f) / 100.f;
		float s = semis();
		double pitchRatio = std::pow(2.0, s / 12.0);
		float bpm = bpmNow.load();
		double spb16 = bpm > 0.f ? 60.0 / bpm / 4.0 * sr : p->loop.length() / len16 / a.sr * sr; // engine samples per 16th
		// the seam: FADE ms at the loop's ends
		double fadeS = std::max(1.0, fadeMs.load() * 0.001 * sr);
		double toEdge = std::min(ph, len16 - ph) * spb16;
		float seam = (float) std::min(1.0, toEdge / fadeS);
		const std::vector<float>& R = a.R.empty() ? a.L : a.R;
		int sync = p->sync;
		if (sync == S_FREE) {
			// the record's own tempo, PITCH changes speed (as a record player)
			double s0 = p->loop.srcAt(0, st), s1 = p->loop.srcAt(len16, st);
			double& fs = main ? freeSrc : freeSrcFade;
			if (fs < s0 || fs >= s1)
				fs = s0;
			double edge = std::min(fs - s0, s1 - fs) / a.sr * sr;
			float g = (float) std::min(1.0, edge / fadeS);
			outL = readAt(a.L, fs) * g, outR = readAt(R, fs) * g;
			fs += a.sr / sr * pitchRatio;
			return;
		}
		if (sync == S_SLICE) {
			// each 16th starts where it is in the record and plays on at the record's speed (PITCH: faster / slower)
			int step = (int) ph;
			double into = (ph - step) * spb16; // engine samples since the 16th began
			double src = p->loop.srcAt(step, st) + into * a.sr / sr * pitchRatio;
			float g = (float) std::min(1.0, into / (0.002 * sr)); // a short fade in each 16th
			float gEnd = (float) std::min(1.0, (spb16 - into) / (0.002 * sr));
			g = std::min(g, std::max(0.f, gEnd));
			// the 16th before rings out under the fade in
			double prevSrc = p->loop.srcAt(step == 0 ? len16 - 1 : step - 1, st) + (into + spb16) * a.sr / sr * pitchRatio;
			float gp = 1.f - g;
			outL = (readAt(a.L, src) * g + readAt(a.L, prevSrc) * gp * (into < 0.002 * sr ? 1.f : 0.f)) * seam;
			outR = (readAt(R, src) * g + readAt(R, prevSrc) * gp * (into < 0.002 * sr ? 1.f : 0.f)) * seam;
			return;
		}
		// STRETCH, REPITCH: the rendered loop if there is one for this tempo, else the record player
		if (!p->stretched.L.empty() && (sync == S_STRETCH || sync == S_REPITCH)) {
			const Audio& b = p->stretched;
			double idx = ph / len16 * b.frames();
			outL = readAt(b.L, idx) * seam;
			outR = readAt(b.R.empty() ? b.L : b.R, idx) * seam;
			return;
		}
		double src = p->loop.srcAt(ph, st);
		outL = readAt(a.L, src) * seam, outR = readAt(R, src) * seam;
	}
	double freeSrcFade = -1;
};

// ------------------------------------------------------------------------------------------------ the panel
struct Display : TransparentWidget {
	Kiste* module = nullptr;
	Rect screen, info; // relative to this widget
	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer != 1)
			return;
		NVGcontext* vg = args.vg;
		auto font = gui::boldFont();
		std::string st;
		std::shared_ptr<Rec> rec;
		std::shared_ptr<Play> pp;
		if (module) {
			std::lock_guard<std::mutex> lk(module->smx);
			st = module->status;
			rec = module->shownRec;
			pp = module->shownPlay;
		}
		Play* p = pp && pp->rec == rec ? pp.get() : nullptr;
		// ---- the screen: the whole record above, the loop below
		float x0 = screen.pos.x, y0 = screen.pos.y, w = screen.size.x, h = screen.size.y;
		float oh = h * 0.28f;
		if (rec && !rec->overview.empty()) {
			int n = (int) rec->overview.size();
			nvgBeginPath(vg);
			for (int i = 0; i < n; i++) {
				float x = x0 + 2 + (w - 4) * i / n, a = rec->overview[i] * oh * 0.45f;
				nvgMoveTo(vg, x, y0 + 1 + oh / 2 - a);
				nvgLineTo(vg, x, y0 + 1 + oh / 2 + a);
			}
			nvgStrokeColor(vg, gui::DIM);
			nvgStrokeWidth(vg, 0.6f);
			nvgStroke(vg);
			if (p) {
				double tot = rec->audio.frames();
				float lx0 = x0 + 2 + (w - 4) * (float) (p->loop.start() / tot), lx1 = x0 + 2 + (w - 4) * (float) (p->loop.end() / tot);
				nvgBeginPath(vg);
				nvgRect(vg, lx0, y0 + 0.5f, std::max(1.5f, lx1 - lx0), oh + 1);
				NVGcolor c = ACC;
				c.a = 0.35f;
				nvgFillColor(vg, c);
				nvgFill(vg);
			}
		}
		float ly = y0 + oh + 4, lh = h - oh - 11;
		if (p && !p->wave.empty()) {
			int n = (int) p->wave.size();
			float cy = ly + lh / 2;
			nvgBeginPath(vg);
			for (int i = 0; i < n; i++) {
				float x = x0 + 2 + (w - 4) * i / n, a = p->wave[i] * lh * 0.48f;
				nvgMoveTo(vg, x, cy - a);
				nvgLineTo(vg, x, cy + a);
			}
			nvgStrokeColor(vg, ACC);
			nvgStrokeWidth(vg, 0.9f);
			nvgStroke(vg);
			// the drums found
			int S = (int) p->hits.steps.size();
			for (int s = 0; s < S; s++) {
				uint8_t b = p->hits.steps[s];
				if (!b)
					continue;
				const char* t = (b & 1) ? "K" : (b & 2) ? "S" : "H";
				gui::text(vg, font, x0 + 2 + (w - 4) * (s + 0.5f) / S, ly - 0.5f, t, 5.0f, gui::TXT, NVG_ALIGN_CENTER, 0.f);
			}
			float ph = module ? module->loopPhase.load() : -1.f;
			if (ph >= 0.f) {
				float x = x0 + 2 + (w - 4) * ph;
				nvgBeginPath(vg);
				nvgMoveTo(vg, x, ly);
				nvgLineTo(vg, x, ly + lh);
				nvgStrokeColor(vg, gui::WHITE);
				nvgStrokeWidth(vg, 1.f);
				nvgStroke(vg);
			}
		}
		// the line under it: BARS, FIND, tempo, status
		std::string line;
		if (module) {
			int bp = (int) module->params[Kiste::BARS_PARAM].getValue();
			int bars = p ? p->loop.bars : module->barsWanted();
			line = string::f("%s%d BAR%s · %s", bp == 0 ? "FOLLOW · " : "", bars, bars > 1 ? "S" : "",
			                 FIND_NAMES[(int) module->params[Kiste::FIND_PARAM].getValue()]);
			if (rec) {
				float b = module->bpmNow.load();
				line += b > 0.f ? string::f(" · %.0f → %.0f BPM", rec->an.bpm, b) : string::f(" · %.0f BPM", rec->an.bpm);
			}
			if (!st.empty())
				line = st;
			else if (module->preloadReady.load())
				line += " · NEXT READY";
			if (module->local.scanning.load())
				line = string::f("SCANNING … %d FILES", module->local.count.load()) + (st.empty() ? "" : " · " + st);
		} else
			line = "FOLLOW · 2 BARS · GROOVE";
		gui::text(vg, font, x0 + w / 2, y0 + h - 1.5f, line, 5.4f, gui::DIM, NVG_ALIGN_CENTER, 0.5f);
		// ---- the info: three lines
		float ix = info.pos.x + 3, iy = info.pos.y;
		std::string l1 = "KISTE", l2 = "PRESS NEXT", l3 = "";
		if (rec) {
			const Meta& m = rec->meta;
			l1 = m.artist.empty() ? m.title : m.artist + " · " + m.title;
			l2 = m.genre;
			if (!m.year.empty())
				l2 += (l2.empty() ? "" : " · ") + m.year;
			l2 += (l2.empty() ? "" : " · ") + (m.source == "ARCHIVE" ? std::string("INTERNET ARCHIVE") : std::string("LOCAL"));
			l3 = string::f("%.0f BPM", rec->an.bpm);
			if (p)
				l3 += string::f(" · LOOP %d OF %d", p->placeIdx + 1, p->placeCount);
			l3 += string::f(" · DIG #%d · KEPT %d", module->digCount.load(), module->keptCount.load());
		} else if (!module)
			l1 = "THE HARMONY SEVEN · LOVE IS A RIVER", l2 = "SOUL · 1974 · INTERNET ARCHIVE", l3 = "96 BPM · LOOP 3 OF 11";
		auto upper = [](std::string s) {
			for (char& c : s)
				c = (char) std::toupper((unsigned char) c);
			return s;
		};
		nvgScissor(vg, info.pos.x, info.pos.y, info.size.x, info.size.y);
		float lh3 = info.size.y / 3.f;
		gui::text(vg, font, ix, iy + lh3 * 0.8f, upper(l1), 6.4f, gui::TXT, NVG_ALIGN_LEFT, 0.6f);
		gui::text(vg, font, ix, iy + lh3 * 1.8f, upper(l2), 6.0f, ACC, NVG_ALIGN_LEFT, 0.6f);
		gui::text(vg, font, ix, iy + lh3 * 2.75f, upper(l3), 5.6f, gui::DIM, NVG_ALIGN_LEFT, 0.6f);
		nvgResetScissor(vg);
	}
};

/** The turning record in SEARCH. */
struct Platter : TransparentWidget {
	Kiste* module = nullptr;
	float angle = 0.f, arm = 0.f;
	void step() override {
		float dt = APP->window->getLastFrameDuration();
		if (!std::isfinite(dt) || dt > 0.2f)
			dt = 0.016f;
		float sp = 0.f;
		bool dig = false;
		if (module) {
			dig = module->digging.load();
			sp = dig ? 4.f : module->speedNow.load() * (module->gateGain > 0.5f ? 1.f : 0.f);
		}
		angle += dt * sp * 2.f * (float) M_PI * 33.3f / 60.f;
		arm += ((dig ? 1.f : 0.f) - arm) * std::min(1.f, dt * 8.f);
		TransparentWidget::step();
	}
	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer != 1)
			return;
		NVGcontext* vg = args.vg;
		float r = box.size.x * 0.44f, cx = box.size.x * 0.42f, cy = box.size.y / 2;
		nvgBeginPath(vg);
		nvgCircle(vg, cx, cy, r);
		nvgFillColor(vg, nvgRGB(0x0b, 0x0c, 0x0f));
		nvgFill(vg);
		for (float g = 0.55f; g < 0.95f; g += 0.1f) {
			nvgBeginPath(vg);
			nvgCircle(vg, cx, cy, r * g);
			nvgStrokeColor(vg, nvgRGB(0x1d, 0x1f, 0x25));
			nvgStrokeWidth(vg, 0.6f);
			nvgStroke(vg);
		}
		// a shine that turns
		nvgBeginPath(vg);
		nvgArc(vg, cx, cy, r * 0.85f, angle, angle + 0.9f, NVG_CW);
		nvgStrokeColor(vg, nvgRGBA(255, 255, 255, 50));
		nvgStrokeWidth(vg, 0.8f);
		nvgStroke(vg);
		nvgBeginPath(vg);
		nvgCircle(vg, cx, cy, r * 0.36f);
		nvgFillColor(vg, ACC);
		nvgFill(vg);
		// a mark on the label, so it is seen to turn
		nvgBeginPath(vg);
		nvgMoveTo(vg, cx + std::cos(angle) * r * 0.1f, cy + std::sin(angle) * r * 0.1f);
		nvgLineTo(vg, cx + std::cos(angle) * r * 0.32f, cy + std::sin(angle) * r * 0.32f);
		nvgStrokeColor(vg, nvgRGB(0x0b, 0x0c, 0x0f));
		nvgStrokeWidth(vg, 1.2f);
		nvgStroke(vg);
		nvgBeginPath(vg);
		nvgCircle(vg, cx, cy, 1.f);
		nvgFillColor(vg, nvgRGB(0x0b, 0x0c, 0x0f));
		nvgFill(vg);
		// the tone arm: on the record, lifted while digging
		float ax = cx + r * 1.25f, ay = cy - r * 0.85f;
		float a0 = 2.2f - arm * 0.5f; // the angle of the arm
		float tx = ax + std::cos(a0) * r * 1.15f, ty = ay + std::sin(a0) * r * 1.15f;
		nvgBeginPath(vg);
		nvgCircle(vg, ax, ay, 2.6f);
		nvgFillColor(vg, nvgRGB(0x3a, 0x3c, 0x45));
		nvgFill(vg);
		nvgBeginPath(vg);
		nvgMoveTo(vg, ax, ay);
		nvgLineTo(vg, tx, ty);
		nvgStrokeColor(vg, gui::DIM);
		nvgStrokeWidth(vg, 1.3f);
		nvgLineCap(vg, NVG_ROUND);
		nvgStroke(vg);
		nvgBeginPath(vg);
		nvgCircle(vg, tx, ty, 1.8f);
		nvgFillColor(vg, gui::TXT);
		nvgFill(vg);
	}
};

template <int R, int G, int B>
using Btn = VCVLightBezel<gui::AccentLight<R, G, B>>;
template <int R, int G, int B>
using Latch = VCVLightBezelLatch<gui::AccentLight<R, G, B>>;

struct KisteWidget : ModuleWidget {
	KisteWidget(Kiste* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Kiste.svg")));
		auto P = [](const float* p) { return mm2px(Vec(p[0], p[1])); };
		auto box = [](Widget* w, const float* f) {
			w->box.pos = mm2px(Vec(f[0], f[1]));
			w->box.size = mm2px(Vec(f[2], f[3]));
		};
		Display* d = new Display;
		d->module = module;
		box(d, L::DISPLAY);
		d->screen = Rect(mm2px(Vec(L::SCREEN[0] - L::DISPLAY[0], L::SCREEN[1] - L::DISPLAY[1])), mm2px(Vec(L::SCREEN[2], L::SCREEN[3])));
		d->info = Rect(mm2px(Vec(L::INFO[0] - L::DISPLAY[0], L::INFO[1] - L::DISPLAY[1])), mm2px(Vec(L::INFO[2], L::INFO[3])));
		addChild(d);

		genra_look::PickField* pf = createWidget<genra_look::PickField>(Vec());
		box(pf, L::PRESETF);
		pf->accent = ACC;
		pf->title = "Search preset";
		pf->count = []() { return NUM_PRESETS; };
		pf->name = [](int i) { return std::string(PRESETS[clamp(i, 0, NUM_PRESETS - 1)].name); };
		pf->current = [=]() { return module ? module->presetIdx : 0; };
		pf->choose = [=](int i) {
			if (module)
				module->choosePreset(i);
		};
		addChild(pf);

		addParam(createLightParamCentered<Btn<0x2e, 0xc4, 0xb6>>(P(L::NEXT), module, Kiste::NEXT_PARAM, Kiste::NEXT_LIGHT));
		addParam(createLightParamCentered<Btn<0x2e, 0xc4, 0xb6>>(P(L::LOOP), module, Kiste::LOOP_PARAM, Kiste::LOOP_LIGHT));
		addParam(createLightParamCentered<Btn<0x2e, 0xc4, 0xb6>>(P(L::BACK), module, Kiste::BACK_PARAM, Kiste::BACK_LIGHT));
		addParam(createLightParamCentered<Btn<0x2e, 0xc4, 0xb6>>(P(L::KEEP), module, Kiste::KEEP_PARAM, Kiste::KEEP_LIGHT));
		lamps(L::FIND, Kiste::FIND_PARAM, NUM_FIND, module);
		lamps(L::SYNC, Kiste::SYNC_PARAM, NUM_SYNC, module);

		field(L::GENRE, Kiste::GENRE_PARAM, NUM_GENRES, "GENRE", [](int i) { return std::string(GENRE_NAMES[i]); }, module);
		field(L::DECADE, Kiste::DECADE_PARAM, NUM_DECADES, "DECADE", [](int i) { return decadeName(i); }, module);
		field(L::BARS, Kiste::BARS_PARAM, 4, "BARS", [](int i) { return std::string(BARS_NAMES[i]); }, module);
		field(L::SOURCE, Kiste::SOURCE_PARAM, 3, "SOURCE", [](int i) { return std::string(SOURCE_NAMES[i]); }, module);

		Platter* pl = new Platter;
		pl->module = module;
		box(pl, L::RECORD);
		addChild(pl);

		addParam(createParamCentered<GSmallKnob>(P(L::RARE), module, Kiste::RARE_PARAM));
		addParam(createParamCentered<GSmallKnob>(P(L::SENS), module, Kiste::SENS_PARAM));
		addParam(createParamCentered<GSmallKnob>(P(L::LKICK), module, Kiste::LKICK_PARAM));
		addParam(createParamCentered<GSmallKnob>(P(L::LSNARE), module, Kiste::LSNARE_PARAM));
		addParam(createParamCentered<GSmallKnob>(P(L::LHAT), module, Kiste::LHAT_PARAM));
		addParam(createParamCentered<GKnob>(P(L::EQLOW), module, Kiste::EQLOW_PARAM));
		addParam(createParamCentered<GKnob>(P(L::EQMID), module, Kiste::EQMID_PARAM));
		addParam(createParamCentered<GKnob>(P(L::EQHIGH), module, Kiste::EQHIGH_PARAM));
		addParam(createLightParamCentered<Latch<0x2e, 0xc4, 0xb6>>(P(L::KLOW), module, Kiste::KLOW_PARAM, Kiste::KLOW_LIGHT));
		addParam(createLightParamCentered<Latch<0x2e, 0xc4, 0xb6>>(P(L::KMID), module, Kiste::KMID_PARAM, Kiste::KMID_LIGHT));
		addParam(createLightParamCentered<Latch<0x2e, 0xc4, 0xb6>>(P(L::KHIGH), module, Kiste::KHIGH_PARAM, Kiste::KHIGH_LIGHT));
		addParam(createParamCentered<GKnob>(P(L::PITCH), module, Kiste::PITCH_PARAM));
		addParam(createParamCentered<GSmallKnob>(P(L::START), module, Kiste::START_PARAM));
		addParam(createParamCentered<GSmallKnob>(P(L::DUST), module, Kiste::DUST_PARAM));
		addParam(createParamCentered<GSmallKnob>(P(L::LEVEL), module, Kiste::LEVEL_PARAM));

		const float* ins[] = {L::GATE, L::VEL, L::CLOCK, L::RESET, L::RETRIG, L::NEXT_IN, L::LOOP_IN, L::START_IN, L::PITCH_IN,
		                      L::IN_KICK, L::IN_SNARE, L::IN_HAT, L::KLOW_IN, L::KMID_IN, L::KHIGH_IN};
		for (int i = 0; i < Kiste::INPUTS_LEN; i++)
			addInput(createInputCentered<PJ301MPort>(P(ins[i]), module, i));
		const float* outs[] = {L::G_KICK, L::G_SNARE, L::G_HAT, L::OUT_L, L::OUT_R};
		for (int i = 0; i < Kiste::OUTPUTS_LEN; i++)
			addOutput(createOutputCentered<PJ301MPort>(P(outs[i]), module, i));
	}

	void lamps(const float* f, int id, int n, Kiste* module) {
		gui::LampRow* lr = createParam<gui::LampRow>(Vec(), module, id);
		lr->place(f, n);
		lr->accent = ACC;
		addParam(lr);
	}
	void field(const float* f, int id, int n, const std::string& title, std::function<std::string(int)> name, Kiste* module) {
		genra_look::ParamField* pf = createParam<genra_look::ParamField>(Vec(), module, id);
		pf->box.pos = mm2px(Vec(f[0], f[1]));
		pf->box.size = mm2px(Vec(f[2], f[3]));
		pf->count = n;
		pf->nameOf = name;
		pf->infoOf = [=](int) { return title; };
		pf->title = title;
		pf->undo = "change " + title;
		addParam(pf);
	}

	void step() override {
		ModuleWidget::step();
		if (Kiste* m = dynamic_cast<Kiste*>(module))
			m->uiStep(APP->window->getLastFrameDuration());
	}

	void appendContextMenu(Menu* menu) override {
		Kiste* m = dynamic_cast<Kiste*>(module);
		if (!m)
			return;
		menu->addChild(new MenuSeparator);
		menu->addChild(createBoolMenuItem("Follow GENRA (tempo, BARS, start/stop)", "", [=]() { return m->followOn; },
		                                  [=](bool v) { m->followOn = v; }));
		std::vector<int64_t> srcs;
		for (int64_t id : APP->engine->getModuleIds())
			if (follow::isSource(APP->engine->getModule(id)))
				srcs.push_back(id);
		if (srcs.size() > 1) {
			menu->addChild(createSubmenuItem("Follow which one", "", [=](Menu* sub) {
				sub->addChild(createCheckMenuItem("The first one found", "", [=]() { return m->genraId.load() < 0; },
				                                  [=]() { m->genraId = -1; }));
				for (int64_t id : srcs) {
					Module* x = APP->engine->getModule(id);
					std::string nm = x && x->model ? x->model->name : "GENRA";
					sub->addChild(createCheckMenuItem(string::f("%s (#%lld)", nm.c_str(), (long long) id), "",
					                                  [=]() { return m->genraId.load() == id; }, [=]() { m->genraId = id; }));
				}
			}));
		}
		menu->addChild(new MenuSeparator);
		menu->addChild(createMenuLabel("CRATES"));
		menu->addChild(createBoolMenuItem("Online search (Internet Archive)", "", [=]() { return m->online.load(); }, [=](bool v) {
			m->online = v;
			m->saveSettings();
		}));
		menu->addChild(createMenuItem("Local folder …", m->localDir.empty() ? "not chosen" : system::getFilename(m->localDir), [=]() {
			char* p = osdialog_file(OSDIALOG_OPEN_DIR, m->localDir.empty() ? nullptr : m->localDir.c_str(), nullptr, nullptr);
			if (p) {
				m->localDir = p;
				std::free(p);
				m->saveSettings();
				m->local.start(m->localDir, false);
			}
		}));
		if (!m->localDir.empty())
			menu->addChild(createMenuItem("Rescan the local folder", string::f("%d files%s", m->local.count.load(),
			                                                                    m->local.scanning.load() ? " …" : ""),
			                              [=]() { m->local.start(m->localDir, true); }));
		menu->addChild(createMenuItem("Keep folder …", m->keepDir, [=]() {
			system::createDirectories(m->keepDir);
			char* p = osdialog_file(OSDIALOG_OPEN_DIR, m->keepDir.c_str(), nullptr, nullptr);
			if (p) {
				m->keepDir = p;
				std::free(p);
				m->saveSettings();
			}
		}));
		menu->addChild(createMenuItem("Open the keep folder", "", [=]() {
			system::createDirectories(m->keepDir);
			system::openDirectory(m->keepDir);
		}));
		menu->addChild(new MenuSeparator);
		menu->addChild(createMenuLabel("PLAYING"));
		menu->addChild(createSubmenuItem("FADE at the loop's ends", string::f("%.0f ms", m->fadeMs.load()), [=](Menu* sub) {
			for (float v : {0.f, 1.f, 3.f, 5.f, 10.f, 20.f})
				sub->addChild(createCheckMenuItem(string::f("%.0f ms", v), "", [=]() { return std::fabs(m->fadeMs.load() - v) < 0.1f; },
				                                  [=]() { m->fadeMs = v; }));
		}));
		static const char* const RQ[3] = {"At once", "On the next beat", "On the next bar"};
		menu->addChild(createIndexSubmenuItem("RETRIG", {RQ[0], RQ[1], RQ[2]}, [=]() { return (size_t) m->retrigQuant.load(); },
		                                      [=](size_t i) { m->retrigQuant = (int) i; }));
	}
};

} // namespace kiste

Model* modelKiste = createModel<kiste::Kiste, kiste::KisteWidget>("Kiste");
