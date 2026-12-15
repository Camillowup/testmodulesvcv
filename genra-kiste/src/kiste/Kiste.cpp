// SPDX-License-Identifier: GPL-3.0-only
// KISTE – the crate digger of GENRA Test (15 Dec 2026, after the plugin DIG by Ramzoid): NEXT pulls a record from the
// Internet Archive or the own music folder (GENRE, DECADE, RARE; nothing found: the filter opens), KISTE finds a loop of
// 1, 2 or 4 bars (FIND: GROOVE / BREAK / MUSIC / ANY; LOOP: the next place in the same record) and plays it in time:
// following GENRA CHOP / TECHNO (right-click › Follow GENRA: tempo, BARS, start/stop), else the CLOCK input (16ths),
// else at the record's own tempo. SYNC: STRETCH / REPITCH / SLICE / FREE. The record's KICK / SNARE / HAT as triggers
// out and as one-shots in (2.0; gone in 2.1), the DJ isolator with kills, VINYL. 2.1: 8 PADS keep loops (in the patch;
// right-click: save again, clear, the loop as WAV raw or as heard), COLOR (FILTER, DRIVE, CRUSH, PUNCH), MP3 tags,
// FIND and SYNC as tabs. 2.2 (Entwurf 9): FIND as a list (+ VOCAL, NO DRUMS, BASS), the tempo reading AUTO / ½ / 1× / ×2,
// BARS as a knob with PART (the song's parts, found by the analysis), POSITION (moves the loop through the song, on
// beats or bars), REVERSE, FOLDER (a part of the local folder, no new scan; each root its own index), the key and the
// chords in the display (for GENRA CHOP later), a warmer CRUSH, finer stretching for big jumps, CLEAR ALL PADS.
// Approved sketch: Project-2501/entwuerfe/kiste/kiste_entwurf9.png. 2.3: STEMS (Demucs v4 fine-tuned through demucs.cpp,
// only on request, the model downloaded once by right-click): DRUMS / BASS / VOCAL / OTHER with level, MUTE, gates and
// outputs; kept for BACK (in memory) and on the PADS (with the patch); saved by right-click. The loop goes to GENRA CHOP
// (it takes it by right-click › Receive the loop from KISTE). Sketch 10 without SAVE and BEST.
#include "../../genra/core/Family.hpp"
#include "../../genra/Follow.hpp"
#include "../../genra/ui/GenraUI.hpp"
#include "../../genra/ui/Look.hpp"
#include "KisteDsp.hpp"
#include "KisteSource.hpp"
#include "KisteTags.hpp"
#include "KisteLayout.hpp"
#include "KisteStems.hpp"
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

static const char* const FIND_NAMES[NUM_FIND] = {"GROOVE", "BREAK", "MUSIC", "ANY", "VOCAL", "NO DRUMS", "BASS"};
enum Sync { S_STRETCH, S_REPITCH, S_SLICE, S_FREE, NUM_SYNC };
static const char* const SYNC_NAMES[NUM_SYNC] = {"STRETCH", "REPITCH", "SLICE", "FREE"};
static const char* const BARS_NAMES[5] = {"FOLLOW", "1 BAR", "2 BARS", "4 BARS", "PART"};
static const char* const TIME_NAMES[4] = {"AUTO", "½", "1×", "×2"};
static const NVGcolor PART_COLORS[6] = {nvgRGB(0x2e, 0xc4, 0xb6), nvgRGB(0x8f, 0x7c, 0xe8), nvgRGB(0xe8, 0x9a, 0x5c),
                                        nvgRGB(0x5c, 0xa8, 0xe8), nvgRGB(0xd8, 0x6c, 0xa8), nvgRGB(0x9a, 0xc4, 0x5c)};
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

/** The stems of a part of a record (a loop with some room around it): DRUMS, BASS, VOCAL, OTHER from `from` on. */
struct StemSet {
	std::weak_ptr<Rec> rec; // whose (a PAD: the PAD's own part of the record)
	double from = 0;        // the record's position of the stems' first sample
	Audio s[stems::NUM_STEMS];
	double to() const { return from + s[0].frames(); }
};

/** What the audio thread plays: built by the worker, never changed after it is handed over. */
struct Play {
	std::shared_ptr<Rec> rec;
	Loop loop;
	int pad = -1;           // a PAD's loop (its record is the part kept on the pad)
	Audio stretched;        // STRETCH (and REPITCH with PITCH): the loop at the tempo `forBpm`, transposed `forSemis`
	float forBpm = 0.f, forSemis = 0.f, forStart = 0.f;
	int find = 0, placeIdx = 0, placeCount = 0;
	int sync = 0;
	std::vector<float> wave; // 160 peaks of the loop (display)
	float tf = 1.f;          // the tempo reading: 0.5, 1, 2
	double nativeBpm = 100;  // the loop's own tempo (the record's, read at tf)
	int part = -1;           // PART: the song's part playing
	bool fellBack = false;   // FIND found nothing of its kind: MUSIC instead
	std::shared_ptr<StemSet> stems;            // (2.3) the loop's stems, if it was split
	Audio stemStretched[stems::NUM_STEMS];     // STRETCH with stems: each stem rendered
	std::vector<float> stemWave[stems::NUM_STEMS]; // their pictures
};

// one step back (BACK): a record and a place in it
struct Step {
	std::shared_ptr<Rec> rec;
	int find, bars, placeIdx;
	int pad;   // -1: a place in a record
	Loop loop; // the loop as it played
	float tf = 1.f;
	int pos = 0;
};

/** A loop kept on a PAD: the part of the record around it (one beat more on each side, for START) and its beats. */
struct Pad {
	std::shared_ptr<Rec> rec;
	Loop loop;
	std::shared_ptr<StemSet> stems; // (2.3) if the loop was split when it was kept
};
static const int NUM_PADS = 8;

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
		ENUMS(PAD_PARAM, 8),
		FILTER_PARAM, DRIVE_PARAM, CRUSH_PARAM, PUNCH_PARAM,
		POS_PARAM, TIME_PARAM, REV_PARAM, // 2.2
		ENUMS(STEM_PARAM, 4), ENUMS(SMUTE_PARAM, 4), // 2.3
		PARAMS_LEN
	};
	enum InputId {
		GATE_INPUT, VEL_INPUT, CLOCK_INPUT, RESET_INPUT, RETRIG_INPUT,
		NEXT_INPUT, LOOP_INPUT, START_INPUT, PITCH_INPUT,
		KICK_INPUT, SNARE_INPUT, HAT_INPUT,
		KLOW_INPUT, KMID_INPUT, KHIGH_INPUT,
		ENUMS(PAD_INPUT, 8),
		POS_INPUT, // 2.2
		ENUMS(SMUTE_INPUT, 4), // 2.3
		INPUTS_LEN
	};
	enum OutputId { KICK_OUTPUT, SNARE_OUTPUT, HAT_OUTPUT, L_OUTPUT, R_OUTPUT, ENUMS(STEM_OUTPUT, 4), OUTPUTS_LEN };
	enum LightId { NEXT_LIGHT, LOOP_LIGHT, BACK_LIGHT, KEEP_LIGHT, KLOW_LIGHT, KMID_LIGHT, KHIGH_LIGHT, ENUMS(PAD_LIGHT, 8), REV_LIGHT, ENUMS(SMUTE_LIGHT, 4), LIGHTS_LEN };
	// (SENS, the drum levels, the KICK / SNARE / HAT jacks: 2.0, gone in 2.1; their ids stay so old patches load)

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
	std::atomic<bool> posBar{true};  // POSITION snaps to bars (else beats); the button in the display
	std::mutex qmx;
	std::string folder;              // under qmx: FOLDER, a part of the local folder ("" all)
	std::vector<std::string> recentDirs; // the local folders chosen before (UI thread; settings)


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
	float curTf = 1.f;
	int curPos = 0;
	double lastPosBuild = 0;
	int curPad = -1;                            // worker: a PAD plays (its loop, not a place)
	Pad pads[NUM_PADS];                         // worker
	std::atomic<int> padFull{0};                // bit i: PAD i holds a loop (lights, menus)
	std::atomic<int> padActive{-1};             // the PAD playing
	std::string padTitle[NUM_PADS];             // under smx (the menu shows what is on a pad)
	// PAD commands from the audio and UI threads (under wmx): what, which
	enum PadCmd { PC_PRESS, PC_SAVE, PC_CLEAR, PC_RAW, PC_FX };
	std::deque<std::pair<int, int>> padCmds;
	json_t* padJson = nullptr;                  // under wmx: the pads of the patch, to load (worker)
	LocalIndex local;
	std::mt19937 rng{std::random_device{}()};

	// ---- the stems (2.3)
	struct ModelHold { // the model in memory; a separation in its own thread keeps it while it runs
		std::mutex mx;
		std::shared_ptr<stems::Models> m;
	};
	std::shared_ptr<ModelHold> modelHold = std::make_shared<ModelHold>();
	struct StemJob {
		std::shared_ptr<Rec> rec;
		double from = 0;
		float sr = 44100.f;
		std::vector<float> L, R, outL[stems::NUM_STEMS], outR[stems::NUM_STEMS];
		std::atomic<float> progress{0.f};
		std::atomic<int> phase{0}; // 1 loading the model, 2 splitting
		std::atomic<bool> done{false}, cancel{false};
		bool ok = false;
		std::string err;
	};
	std::shared_ptr<StemJob> stemJob;               // worker
	std::deque<std::shared_ptr<StemSet>> stemCache; // worker: the last loops split (BACK, the same place again)
	std::atomic<bool> reqStems{false};
	std::atomic<int> stemPhase{0};          // display: 0 nothing, 1 loading the model, 2 splitting
	std::atomic<float> stemProgress{0.f};
	float stemGain[stems::NUM_STEMS] = {1, 1, 1, 1}; // audio thread (smoothed)
	float lastStemKey = -1.f;                         // worker: the STEMS knobs as last seen
	struct Download { // the model's download (a thread of its own)
		std::atomic<float> progress{0.f};
		std::atomic<bool> done{false};
		bool ok = false;
		std::string err;
	};
	std::mutex dlMx;
	std::shared_ptr<Download> download; // under dlMx
	static std::string modelDir() { return asset::user("GenraKiste/demucs"); }
	// stem commands (UI -> worker, under wmx): -1 save all, 0..3 save one
	std::deque<int> stemCmds;
	// GENRA CHOP takes the loop from here (right-click › Receive the loop from KISTE)
	static std::string chopDir() { return asset::user("GenraKiste/to-chop"); }
	double chopWriteAt = -1; // worker: when to write it next (after a change)
	std::string chopKey;      // worker: what was written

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
	dsp::SchmittTrigger btn[4], btnIn[2], clockT, resetT, retrigT, padBtn[NUM_PADS], padIn[NUM_PADS];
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

	Isolator iso;
	Color color;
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
		                                                          "MUSIC (little or no drums)", "ANY (anywhere on the bar)",
		                                                          "VOCAL (singing; rough, without stems)",
		                                                          "NO DRUMS (none at all)", "BASS (the bass alone or in front)"});
		std::vector<std::string> gn(GENRE_NAMES, GENRE_NAMES + NUM_GENRES), dn;
		for (int d = 0; d < NUM_DECADES; d++)
			dn.push_back(decadeName(d));
		configSwitch(GENRE_PARAM, 0.f, NUM_GENRES - 1, 0.f, "GENRE", gn);
		configSwitch(DECADE_PARAM, 0.f, NUM_DECADES - 1, 0.f, "DECADE", dn);
		configSwitch(BARS_PARAM, 0.f, 4.f, 0.f, "BARS", {"FOLLOW (GENRA's BARS; 2 without GENRA)", "1 bar", "2 bars", "4 bars",
		                                                "PART (a whole part of the song: verse, chorus …)"});
		configSwitch(SOURCE_PARAM, 0.f, 2.f, 0.f, "SOURCE", {"ARCHIVE (Internet Archive)", "LOCAL (your music folder)", "BOTH"});
		configParam(RARE_PARAM, 0.f, 1.f, 0.3f, "RARE (0: well known, 1: the deep end)", "%", 0.f, 100.f);
		for (int i : {SENS_PARAM, LKICK_PARAM, LSNARE_PARAM, LHAT_PARAM}) // 2.0, not used any more
			configParam(i, 0.f, 1.f, 0.5f, "(not used)");
		for (int i = 0; i < NUM_PADS; i++)
			configButton(PAD_PARAM + i, string::f("PAD %d (empty: keep the loop playing; full: play it; right-click: more)", i + 1));
		configParam(FILTER_PARAM, 0.f, 1.f, 0.5f, "FILTER (left: low pass, right: high pass, middle: off)");
		configParam(DRIVE_PARAM, 0.f, 1.f, 0.f, "DRIVE (tape saturation)", "%", 0.f, 100.f);
		configParam(CRUSH_PARAM, 0.f, 1.f, 0.f, "CRUSH (old samplers: MPC60 … SP-1200 … broken)", "%", 0.f, 100.f);
		configParam(PUNCH_PARAM, 0.f, 1.f, 0.f, "PUNCH (compressor)", "%", 0.f, 100.f);
		configParam(POS_PARAM, -1.f, 1.f, 0.f, "POSITION (moves the loop through the song; PART: from part to part)", "%", 0.f, 100.f);
		configSwitch(TIME_PARAM, 0.f, 3.f, 0.f, "TEMPO READING", {"AUTO (half or double time if that is nearer the tempo)",
		                                                          "½ (half time)", "1×", "×2 (double time)"});
		configSwitch(REV_PARAM, 0.f, 1.f, 0.f, "REVERSE", {"off", "backwards"});
		for (int k = 0; k < stems::NUM_STEMS; k++) {
			std::string n = stems::STEM_NAMES[k];
			configParam(STEM_PARAM + k, 0.f, 1.f, 1.f, n + " (the stem's level; turning it splits the loop if it is not yet)", "%", 0.f, 100.f);
			configSwitch(SMUTE_PARAM + k, 0.f, 1.f, 0.f, "MUTE " + n + " (right-click: save the stem as WAV)", {"on", "muted"});
			configInput(SMUTE_INPUT + k, "MUTE " + n + " gate (high: muted)");
			configOutput(STEM_OUTPUT + k, n + " (stereo: 2 channels; after its level and MUTE, before EQ and COLOR)");
			paramQuantities[SMUTE_PARAM + k]->randomizeEnabled = false;
		}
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
		for (int i : {FIND_PARAM, GENRE_PARAM, DECADE_PARAM, BARS_PARAM, SOURCE_PARAM, SYNC_PARAM, KLOW_PARAM, KMID_PARAM, KHIGH_PARAM,
		              TIME_PARAM, REV_PARAM})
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
		for (int i : {KICK_INPUT, SNARE_INPUT, HAT_INPUT})
			configInput(i, "(not used)");
		for (int i = 0; i < NUM_PADS; i++)
			configInput(PAD_INPUT + i, string::f("PAD %d trigger (plays it, if it is full)", i + 1));
		configInput(KLOW_INPUT, "KILL LOW gate");
		configInput(KMID_INPUT, "KILL MID gate");
		configInput(KHIGH_INPUT, "KILL HIGH gate");
		configInput(POS_INPUT, "POSITION CV (±5 V: the whole range)");
		for (int i : {KICK_OUTPUT, SNARE_OUTPUT, HAT_OUTPUT})
			configOutput(i, "(not used)");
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
		if (stemJob)
			stemJob->cancel = true; // (it ends by itself; it keeps its own copy of the audio and the model)
		local.halt();
		alive.clear(); // (the audio thread does not run any more)
		if (padJson)
			json_decref(padJson);
		if (padsState)
			json_decref(padsState);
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
		if ((v = json_object_get(r, "recentDirs")) && json_is_array(v))
			for (size_t i = 0; i < json_array_size(v); i++)
				if (json_is_string(json_array_get(v, i)))
					recentDirs.push_back(json_string_value(json_array_get(v, i)));
		json_decref(r);
		if (!localDir.empty() && std::find(recentDirs.begin(), recentDirs.end(), localDir) == recentDirs.end())
			recentDirs.insert(recentDirs.begin(), localDir);
		if (keepDir.empty())
			keepDir = system::isDirectory("D:/") ? "D:/Samples/KISTE" : asset::user("GenraKiste/keep");
	}
	void saveSettings() {
		system::createDirectories(system::getDirectory(settingsPath()));
		json_t* r = json_object();
		json_object_set_new(r, "localDir", json_string(localDir.c_str()));
		json_object_set_new(r, "keepDir", json_string(keepDir.c_str()));
		json_object_set_new(r, "online", json_boolean(online.load()));
		json_t* rd = json_array();
		for (const std::string& d : recentDirs)
			json_array_append_new(rd, json_string(d.c_str()));
		json_object_set_new(r, "recentDirs", rd);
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
		json_object_set_new(r, "posBar", json_boolean(posBar.load()));
		{
			std::lock_guard<std::mutex> lq(qmx);
			json_object_set_new(r, "folder", json_string(folder.c_str()));
		}
		std::lock_guard<std::mutex> lk(smx);
		if (padsState)
			json_object_set(r, "pads", padsState);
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
		if ((v = json_object_get(r, "posBar")))
			posBar = !json_is_false(v);
		if ((v = json_object_get(r, "folder")) && json_is_string(v)) {
			std::lock_guard<std::mutex> lq(qmx);
			folder = json_string_value(v);
		}
		// the PADS of the patch (their audio is in the patch's own folder)
		if (json_t* pj = json_object_get(r, "pads")) {
			std::lock_guard<std::mutex> lk(wmx);
			if (padJson)
				json_decref(padJson);
			padJson = json_deep_copy(pj);
			wcv.notify_all();
		}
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
	json_t* padsState = nullptr; // under smx: what dataToJson writes about the PADS (the worker keeps it up to date)

	// ---------------------------------------------------------------- what the knobs say (any thread)
	/** 1, 2, 4 bars; 0: PART. */
	int barsWanted() {
		int b = (int) std::round(params[BARS_PARAM].getValue());
		if (b == 1)
			return 1;
		if (b == 2)
			return 2;
		if (b == 3)
			return 4;
		if (b == 4)
			return 0;
		int g = genraBars.load();
		return g > 0 ? g : 2;
	}
	Query query() {
		Query q;
		q.genre = (int) params[GENRE_PARAM].getValue();
		q.decade = (int) params[DECADE_PARAM].getValue();
		q.rare = params[RARE_PARAM].getValue();
		std::lock_guard<std::mutex> lq(qmx);
		q.folder = folder;
		return q;
	}
	/** The tempo reading for a record: ½, 1×, ×2, or AUTO (the one nearer the tempo playing). */
	float tempoReading(const Rec& r) {
		int t = (int) std::round(params[TIME_PARAM].getValue());
		if (t == 1)
			return 0.5f;
		if (t == 2)
			return 1.f;
		if (t == 3)
			return 2.f;
		int sync = (int) params[SYNC_PARAM].getValue();
		return sync == S_FREE ? 1.f : autoTempo(r.an.bpm, bpmNow.load());
	}
	float posValue() {
		float v = params[POS_PARAM].getValue();
		if (inputs[POS_INPUT].isConnected())
			v += inputs[POS_INPUT].getVoltage() / 5.f;
		return clamp(v, -1.f, 1.f);
	}
	/** POSITION as a shift: in the record's beats (on bars: whole bars), PART: in parts. */
	int posOffset(const Rec& r, int bars) {
		float v = posValue();
		if (bars == 0 && r.an.partCount() > 0)
			return (int) std::lround(v * r.an.partCount());
		int unit = posBar.load() ? 4 : 1;
		int total = (int) r.an.beats.size();
		return (int) std::lround(v * total / unit) * unit;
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
		classifyFile(path, g, d);
		m.genre = g ? GENRE_NAMES[(int) g] : "";
		m.year = d ? decadeName(d) : "";
		Tags t; // an MP3's own tags win
		if (readTags(path, t)) {
			if (!t.artist.empty())
				m.artist = t.artist;
			if (!t.title.empty())
				m.title = t.title;
			if (t.year)
				m.year = std::to_string(t.year);
			if (!t.genre.empty() && !genreOfText(t.genre))
				m.genre = t.genre; // a genre the filter does not know: shown as it is
		}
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

	/** The places of FIND for a loop of `bars` (0: PART) read at tf; nothing of its kind: MUSIC, then ANY. */
	static const std::vector<Place>& placesFor(const Analysis& an, int find, int bars, float tf, bool& fell) {
		int srcBars = bars > 0 ? clamp((int) std::lround(bars / tf), 1, 4) : 1;
		const std::vector<Place>* pl = &an.places[barsIndex(srcBars)][find];
		fell = false;
		if (pl->empty() && find >= F_VOCAL)
			pl = &an.places[barsIndex(srcBars)][F_MUSIC], fell = true;
		if (pl->empty())
			pl = &an.places[barsIndex(srcBars)][F_ANY], fell = find != F_ANY;
		return *pl;
	}

	/** Build what plays: the place `idx` of FIND, `bars` long (0: the part around it), read at tf, moved by pos. */
	Play* build(const std::shared_ptr<Rec>& r, int find, int bars, int idx, float tf, int pos) {
		const Analysis& an = r->an;
		bool fell;
		const std::vector<Place>& pl = placesFor(an, find, bars, tf, fell);
		if (pl.empty())
			return nullptr;
		idx = ((idx % (int) pl.size()) + (int) pl.size()) % (int) pl.size();
		int beat = pl[idx].beat;
		Loop lp;
		int part = -1;
		if (bars == 0 && an.partCount() > 0) {
			// PART: the part around the place, POSITION goes from part to part
			part = clamp(an.partOfBeat(beat) + pos, 0, an.partCount() - 1);
			const Part& pt = an.parts[part];
			beat = an.barBeat[pt.startBar];
			int lb = std::max(1, (int) std::lround((pt.endBar - pt.startBar) * tf));
			bool ok = false;
			for (; lb >= 1 && !ok; lb--)
				ok = makeLoopT(an, beat, lb, tf, lp);
			if (!ok)
				return nullptr;
		} else {
			int b = bars > 0 ? bars : 4;
			int need = (int) std::ceil(4.0 * b / tf);
			int last = (int) an.beats.size() - 1 - need;
			if (last < 0)
				return nullptr;
			beat = clamp(beat + pos, 0, last);
			if (posBar.load() || pos == 0) // (on a downbeat)
				while (beat > 0 && ((beat - an.downPhase) % 4 + 4) % 4 != 0)
					beat--;
			if (!makeLoopT(an, beat, b, tf, lp))
				return nullptr;
		}
		Play* p = buildFrom(r, lp, -1, -1.f, tf);
		p->find = find, p->placeIdx = idx, p->placeCount = (int) pl.size();
		p->part = part, p->fellBack = fell;
		return p;
	}

	/** What plays, from a record and a loop in it (a place, or a PAD's loop). */
	Play* buildFrom(const std::shared_ptr<Rec>& r, const Loop& lp, int pad, float bpm = -1.f, float tf = 1.f) {
		Play* p = new Play;
		p->rec = r;
		p->loop = lp;
		p->pad = pad;
		p->placeCount = 1;
		p->tf = tf;
		p->nativeBpm = lp.bpm(r->audio.sr);
		// the loop's picture
		const int N = 160;
		int bars = lp.bars;
		p->wave.assign(N, 0.f);
		for (int i = 0; i < N; i++) {
			double a = lp.srcAt(16.0 * bars * i / N, 0), b = lp.srcAt(16.0 * bars * (i + 1) / N, 0);
			float m = 0;
			for (long k = (long) a; k < (long) b; k += 4)
				if (k >= 0 && k < (long) r->audio.frames())
					m = std::max(m, std::fabs(r->audio.L[k]));
			p->wave[i] = m;
		}
		float mx = *std::max_element(p->wave.begin(), p->wave.end()) + 1e-6f;
		for (float& v : p->wave)
			v /= mx;
		// its stems, if it was split (and their pictures, on the same scale as the whole)
		p->stems = stemsFor(r, lp, pad);
		if (p->stems)
			for (int k = 0; k < stems::NUM_STEMS; k++) {
				const Audio& b = p->stems->s[k];
				p->stemWave[k].assign(N, 0.f);
				for (int i = 0; i < N; i++) {
					double a = lp.srcAt(16.0 * bars * i / N, 0) - p->stems->from, e = lp.srcAt(16.0 * bars * (i + 1) / N, 0) - p->stems->from;
					float m = 0;
					for (long k2 = (long) a; k2 < (long) e; k2 += 4)
						if (k2 >= 0 && k2 < (long) b.frames())
							m = std::max(m, std::fabs(b.L[k2]));
					p->stemWave[k][i] = m / mx;
				}
			}
		stretchFor(p, bpm);
		return p;
	}

	/** The stems of a loop, if it was split: on its PAD, or among the last ones split (worker). */
	std::shared_ptr<StemSet> stemsFor(const std::shared_ptr<Rec>& r, const Loop& lp, int pad) {
		if (pad >= 0 && pad < NUM_PADS && pads[pad].rec == r && pads[pad].stems)
			return pads[pad].stems;
		for (int i = 0; i < NUM_PADS; i++)
			if (pads[i].rec == r && pads[i].stems)
				return pads[i].stems;
		for (auto it = stemCache.rbegin(); it != stemCache.rend(); ++it) {
			const std::shared_ptr<StemSet>& ss = *it;
			if (ss->rec.lock() == r && ss->from <= lp.start() + 1 && ss->to() >= lp.end() - 1)
				return ss;
		}
		return nullptr;
	}

	/** Build again what plays now (the tempo, PITCH, START or SYNC changed). */
	Play* rebuild() {
		if (!cur)
			return nullptr;
		if (curPad >= 0 && pads[curPad].rec == cur)
			return buildFrom(cur, pads[curPad].loop, curPad);
		if (curFromStep) // BACK: the loop as it was
			return buildFrom(cur, stepLoop, -1, -1.f, curTf);
		return build(cur, curFind, curBars, curPlace, curTf, curPos);
	}

	// ---------------------------------------------------------------- the PADS (worker)
	// The patch's own folder for the PADS' WAVs. Only the UI thread may ask Rack for it (APP exists per thread: on the
	// worker it is null, which crashed 2.1.0), so uiStep keeps it here.
	std::mutex dirMx;
	std::string storageDir; // under dirMx
	std::string padDir() {
		std::lock_guard<std::mutex> lk(dirMx);
		return storageDir;
	}
	std::string padFile(int i) {
		std::string d = padDir();
		return d.empty() ? "" : system::join(d, string::f("pad%d.wav", i + 1));
	}

	void setPadBits() {
		int bits = 0;
		for (int i = 0; i < NUM_PADS; i++)
			if (pads[i].rec)
				bits |= 1 << i;
		padFull = bits;
		// what the patch keeps about them (dataToJson), what the menus show
		json_t* a = json_array();
		std::lock_guard<std::mutex> lk(smx);
		for (int i = 0; i < NUM_PADS; i++) {
			const Pad& pd = pads[i];
			if (!pd.rec) {
				json_array_append_new(a, json_null());
				padTitle[i] = "";
				continue;
			}
			const Meta& m = pd.rec->meta;
			json_t* o = json_object();
			json_object_set_new(o, "bars", json_integer(pd.loop.bars));
			json_object_set_new(o, "bpm", json_real(pd.rec->an.bpm));
			json_t* b = json_array();
			for (double v : pd.loop.beatPos)
				json_array_append_new(b, json_real(v));
			json_object_set_new(o, "beats", b);
			json_object_set_new(o, "artist", json_string(m.artist.c_str()));
			json_object_set_new(o, "title", json_string(m.title.c_str()));
			json_object_set_new(o, "year", json_string(m.year.c_str()));
			json_object_set_new(o, "genre", json_string(m.genre.c_str()));
			json_object_set_new(o, "source", json_string(m.source.c_str()));
			json_array_append_new(a, o);
			padTitle[i] = (m.artist.empty() ? "" : m.artist + " · ") + m.title;
		}
		if (padsState)
			json_decref(padsState);
		padsState = a;
	}

	/** Keep the loop playing on PAD i: the part of the record around it, as WAV in the patch's folder. */
	void savePad(int i) {
		Play* p = alive.empty() ? nullptr : alive.back().get();
		if (!p || !p->rec) {
			setStatus("NOTHING TO KEEP · PRESS NEXT");
			return;
		}
		const Rec& r = *p->rec;
		double beat = p->loop.length() / (4.0 * p->loop.bars);
		long s0 = std::max(0L, (long) std::floor(p->loop.start() - beat * 1.1));
		long s1 = std::min((long) r.audio.frames(), (long) std::ceil(p->loop.end() + beat * 1.1));
		if (s1 - s0 < 256)
			return;
		std::shared_ptr<Rec> nr = std::make_shared<Rec>();
		nr->meta = r.meta;
		nr->audio.sr = r.audio.sr;
		nr->audio.L.assign(r.audio.L.begin() + s0, r.audio.L.begin() + s1);
		if (!r.audio.R.empty())
			nr->audio.R.assign(r.audio.R.begin() + s0, r.audio.R.begin() + s1);
		nr->an.sr = r.audio.sr;
		nr->an.bpm = r.an.bpm;
		nr->an.ok = true;
		makeOverview(*nr);
		Loop lp = p->loop;
		for (double& v : lp.beatPos)
			v -= s0;
		lp.beat = 0;
		std::string file = padFile(i);
		if (file.empty()) {
			setStatus("PAD NOT SAVED · TRY AGAIN");
			return;
		}
		system::createDirectories(padDir());
		if (!writeWav(file, nr->audio, 0, nr->audio.frames(), 32)) {
			setStatus("PAD NOT SAVED");
			return;
		}
		pads[i].rec = nr;
		pads[i].loop = lp;
		pads[i].stems.reset();
		removePadStems(i);
		// the stems come along (in the PAD's own part of the record, as WAVs next to it)
		if (p->stems) {
			std::shared_ptr<StemSet> ps = std::make_shared<StemSet>();
			ps->rec = nr;
			ps->from = 0;
			bool ok = true;
			for (int k = 0; k < stems::NUM_STEMS && ok; k++) {
				const Audio& b = p->stems->s[k];
				Audio& o = ps->s[k];
				o.sr = b.sr;
				size_t n = (size_t) (s1 - s0);
				o.L.assign(n, 0.f), o.R.assign(n, 0.f);
				for (size_t j = 0; j < n; j++) {
					long q = s0 + (long) j - (long) std::llround(p->stems->from);
					if (q >= 0 && q < (long) b.frames())
						o.L[j] = b.L[q], o.R[j] = (b.R.empty() ? b.L : b.R)[q];
				}
				ok = writeWav(padStemFile(i, k), o, 0, o.frames(), 32);
			}
			if (ok)
				pads[i].stems = ps;
		}
		setPadBits();
		setStatus(string::f("PAD %d KEPT%s", i + 1, pads[i].stems ? " WITH STEMS" : ""));
	}

	std::string padStemFile(int i, int k) {
		std::string d = padDir();
		return d.empty() ? "" : system::join(d, string::f("pad%d-%s.wav", i + 1, string::lowercase(stems::STEM_NAMES[k]).c_str()));
	}
	void removePadStems(int i) {
		for (int k = 0; k < stems::NUM_STEMS; k++) {
			std::string f = padStemFile(i, k);
			if (!f.empty() && system::isFile(f))
				system::remove(f);
		}
	}

	void clearPad(int i) {
		if (!pads[i].rec)
			return;
		std::string file = padFile(i);
		if (!file.empty())
			system::remove(file);
		removePadStems(i);
		pads[i] = Pad();
		if (curPad == i)
			curPad = -1, padActive = -1;
		setPadBits();
	}

	void playPad(int i) {
		if (!pads[i].rec)
			return;
		if (cur)
			pushHistory();
		cur = pads[i].rec;
		curPad = i;
		padActive = i;
		handOver(buildFrom(cur, pads[i].loop, i));
		showRec(cur);
	}

	/** The PADS of a patch: their WAVs from the patch's folder. */
	void loadPads(json_t* a) {
		for (int i = 0; i < NUM_PADS && i < (int) json_array_size(a); i++) {
			json_t* o = json_array_get(a, i);
			pads[i] = Pad();
			if (!json_is_object(o))
				continue;
			std::shared_ptr<Rec> r = std::make_shared<Rec>();
			std::string err;
			if (!decodeFile(padFile(i), r->audio, err))
				continue;
			auto str = [&](const char* k) {
				json_t* v = json_object_get(o, k);
				return json_is_string(v) ? std::string(json_string_value(v)) : std::string();
			};
			r->meta.artist = str("artist"), r->meta.title = str("title"), r->meta.year = str("year");
			r->meta.genre = str("genre"), r->meta.source = str("source");
			r->an.sr = r->audio.sr;
			r->an.bpm = (float) json_number_value(json_object_get(o, "bpm"));
			r->an.ok = true;
			makeOverview(*r);
			Loop lp;
			lp.bars = std::max(1, (int) json_integer_value(json_object_get(o, "bars")));
			json_t* b = json_object_get(o, "beats");
			for (size_t k = 0; k < json_array_size(b); k++)
				lp.beatPos.push_back(json_number_value(json_array_get(b, k)));
			if ((int) lp.beatPos.size() != 4 * lp.bars + 1)
				continue;
			pads[i].rec = r;
			pads[i].loop = lp;
			// its stems, if they were kept with it
			std::shared_ptr<StemSet> ps = std::make_shared<StemSet>();
			ps->rec = r;
			bool all = true;
			for (int k = 0; k < stems::NUM_STEMS && all; k++)
				all = system::isFile(padStemFile(i, k)) && decodeFile(padStemFile(i, k), ps->s[k], err) &&
				      ps->s[k].frames() == r->audio.frames();
			if (all)
				pads[i].stems = ps;
		}
		setPadBits();
	}

	/** A PAD's loop as WAV in KEEP/Loops: raw (the record's tempo, no effects) or as heard (the tempo now, EQ, COLOR,
	 *  VINYL). */
	void exportPad(int i, bool fx) {
		const Pad& pd = pads[i];
		if (!pd.rec)
			return;
		const Rec& r = *pd.rec;
		std::string dir = system::join(keepDir, "Loops");
		system::createDirectories(dir);
		std::string base = safeName((r.meta.artist.empty() ? "" : r.meta.artist + " - ") + r.meta.title);
		Audio out;
		out.sr = r.audio.sr;
		float bpmOut;
		if (!fx) {
			long a = (long) std::llround(pd.loop.start()), b = (long) std::llround(pd.loop.end());
			a = std::max(0L, a), b = std::min((long) r.audio.frames(), b);
			out.L.assign(r.audio.L.begin() + a, r.audio.L.begin() + b);
			out.R.assign((r.audio.R.empty() ? r.audio.L : r.audio.R).begin() + a, (r.audio.R.empty() ? r.audio.L : r.audio.R).begin() + b);
			bpmOut = (float) pd.loop.bpm(r.audio.sr);
			if (params[REV_PARAM].getValue() > 0.5f) // (raw, but as it plays: backwards)
				std::reverse(out.L.begin(), out.L.end()), std::reverse(out.R.begin(), out.R.end());
		} else {
			float bpm = bpmNow.load();
			int sync = (int) params[SYNC_PARAM].getValue();
			if (bpm <= 1.f || sync == S_FREE)
				bpm = (float) pd.loop.bpm(r.audio.sr);
			std::unique_ptr<Play> p(buildFrom(pd.rec, pd.loop, i, bpm));
			int bars = pd.loop.bars;
			double len16 = 16.0 * bars;
			double spb16 = 60.0 / bpm / 4.0 * out.sr;
			size_t n = (size_t) std::llround(len16 * spb16);
			Isolator is;
			Color co;
			Vinyl vi;
			is.setup(out.sr), co.setup(out.sr), vi.setup(out.sr);
			float tg[3];
			const int kp[3] = {KLOW_PARAM, KMID_PARAM, KHIGH_PARAM}, eq[3] = {EQLOW_PARAM, EQMID_PARAM, EQHIGH_PARAM};
			for (int b = 0; b < 3; b++)
				tg[b] = params[kp[b]].getValue() > 0.5f ? 0.f : Isolator::gainOf(params[eq[b]].getValue());
			is.g[0] = tg[0], is.g[1] = tg[1], is.g[2] = tg[2];
			out.L.resize(n), out.R.resize(n);
			float st = std::round(startBeats() * 100.f) / 100.f, se = semis();
			// twice round: the second time the filters already know the loop, so its end meets its start
			for (int pass = 0; pass < 2; pass++)
				for (size_t k = 0; k < n; k++) {
					float l = 0, rr = 0, xl[stems::NUM_STEMS], xr[stems::NUM_STEMS];
					Tap t;
					sampleAt(p.get(), k / spb16, spb16, out.sr, st, se, sync == S_FREE ? S_REPITCH : sync, t,
					         params[REV_PARAM].getValue() > 0.5f);
					mixTap(t, l, rr, xl, xr, nullptr);
					is.process(l, rr, tg);
					co.process(l, rr, params[FILTER_PARAM].getValue(), params[DRIVE_PARAM].getValue(),
					           params[CRUSH_PARAM].getValue(), params[PUNCH_PARAM].getValue());
					vi.process(l, rr, params[DUST_PARAM].getValue());
					if (pass == 1)
						out.L[k] = l, out.R[k] = rr;
				}
			bpmOut = bpm;
		}
		std::string path = system::join(dir, base + string::f(" %.0fbpm %s.wav", bpmOut, fx ? "fx" : "raw"));
		bool ok = writeWav(path, out, 0, out.frames(), 24);
		setStatus(ok ? "SAVED · " + system::getFilename(path) : "SAVING FAILED");
	}

	void padCommands() {
		std::deque<std::pair<int, int>> cmds;
		{
			std::lock_guard<std::mutex> lk(wmx);
			cmds.swap(padCmds);
		}
		int press = padPress.exchange(0);
		for (int i = 0; i < NUM_PADS; i++)
			if (press >> i & 1)
				cmds.push_back({PC_PRESS, i});
		for (const auto& c : cmds) {
			int i = clamp(c.second, 0, NUM_PADS - 1);
			if (c.first == PC_PRESS)
				pads[i].rec ? playPad(i) : savePad(i);
			else if (c.first == PC_SAVE)
				savePad(i);
			else if (c.first == PC_CLEAR)
				clearPad(i);
			else
				exportPad(i, c.first == PC_FX);
		}
	}
	std::atomic<int> padPress{0}; // bit i: PAD i pressed (audio thread)

	// ---------------------------------------------------------------- the stems (worker)
	/** A wish to split (a STEMS knob or MUTE moved, or right-click), the separation running, its result. */
	void stemStep() {
		float key = 0.f;
		for (int k = 0; k < stems::NUM_STEMS; k++)
			key += params[STEM_PARAM + k].getValue() * (k + 1) * 7.f + params[SMUTE_PARAM + k].getValue() * (k + 3) * 13.f;
		Play* sp = alive.empty() ? nullptr : alive.back().get();
		bool moved = lastStemKey >= 0.f && std::fabs(key - lastStemKey) > 1e-4f;
		lastStemKey = key;
		if (moved && sp && !sp->stems && !stemJob)
			reqStems = true;
		if (reqStems.exchange(false) && sp && !stemJob) {
			if (sp->stems)
				setStatus("STEMS ARE THERE");
			else
				startStems(sp);
		}
		if (stemJob && stemJob->done.load())
			finishStems();
		stemPhase = stemJob ? std::max(1, stemJob->phase.load()) : 0;
		stemProgress = stemJob ? stemJob->progress.load() : 0.f;
		// saving by right-click
		std::deque<int> cmds;
		{
			std::lock_guard<std::mutex> lk(wmx);
			cmds.swap(stemCmds);
		}
		for (int c : cmds)
			saveStems(c);
	}

	void startStems(Play* p) {
		std::string dir = modelDir();
		if (!stems::modelPresent(dir)) {
			setStatus("STEMS: RIGHT-CLICK › STEMS › DOWNLOAD THE MODEL (340 MB)");
			return;
		}
		const Rec& r = *p->rec;
		double beat = p->loop.length() / (4.0 * p->loop.bars);
		// the loop with room around it (START moves it by up to a beat; the seams stay clean)
		long s0 = std::max(0L, (long) std::floor(p->loop.start() - beat * 1.5));
		long s1 = std::min((long) r.audio.frames(), (long) std::ceil(p->loop.end() + beat * 1.5));
		if (s1 - s0 < 2048)
			return;
		std::shared_ptr<StemJob> j = std::make_shared<StemJob>();
		j->rec = p->rec;
		j->from = (double) s0;
		j->sr = r.audio.sr;
		j->L.assign(r.audio.L.begin() + s0, r.audio.L.begin() + s1);
		const std::vector<float>& R = r.audio.R.empty() ? r.audio.L : r.audio.R;
		j->R.assign(R.begin() + s0, R.begin() + s1);
		j->phase = 1;
		std::shared_ptr<ModelHold> hold = modelHold;
		// (the thread keeps the job and the model; the module may go meanwhile)
		std::thread([j, hold, dir]() {
			std::shared_ptr<stems::Models> m;
			{
				std::lock_guard<std::mutex> lk(hold->mx);
				if (!hold->m) {
					std::string e;
					hold->m = stems::loadModels(dir, e);
					if (!hold->m)
						j->err = e;
				}
				m = hold->m;
			}
			if (m && !j->cancel.load()) {
				j->phase = 2;
				j->ok = stems::separate(*m, j->L, j->R, j->sr, j->outL, j->outR, j->progress, j->cancel, j->err);
			}
			j->done = true;
		}).detach();
		stemJob = j;
		setStatus("");
	}

	void finishStems() {
		std::shared_ptr<StemJob> j = stemJob;
		stemJob.reset();
		if (!j->ok) {
			setStatus("STEMS: " + (j->err.empty() ? std::string("FAILED") : upperText(j->err)));
			return;
		}
		std::shared_ptr<StemSet> ss = std::make_shared<StemSet>();
		ss->rec = j->rec;
		ss->from = j->from;
		for (int k = 0; k < stems::NUM_STEMS; k++) {
			ss->s[k].sr = j->sr;
			ss->s[k].L.swap(j->outL[k]);
			ss->s[k].R.swap(j->outR[k]);
		}
		stemCache.push_back(ss);
		while (stemCache.size() > 10) // (~30 MB each)
			stemCache.pop_front();
		setStatus("STEMS READY");
		// what plays now: built again, with its stems
		Play* sp = alive.empty() ? nullptr : alive.back().get();
		if (sp && sp->rec == j->rec && !sp->stems) {
			Play* np = rebuild();
			if (np && curPad < 0)
				np->find = curFind;
			handOver(np);
		}
	}
	static std::string upperText(std::string s) {
		for (char& c : s)
			c = (char) std::toupper((unsigned char) c);
		return s;
	}

	/** The playing loop's stems as WAV in KEEP/Stems (raw: the record's tempo; REVERSE as it plays). which: -1 all. */
	void saveStems(int which) {
		Play* p = alive.empty() ? nullptr : alive.back().get();
		if (!p || !p->stems) {
			setStatus("NO STEMS YET · TURN A STEMS KNOB TO SPLIT");
			return;
		}
		const Rec& r = *p->rec;
		std::string dir = system::join(keepDir, "Stems");
		system::createDirectories(dir);
		std::string base = safeName((r.meta.artist.empty() ? "" : r.meta.artist + " - ") + r.meta.title);
		double bpm = p->loop.bpm(r.audio.sr);
		bool rev = params[REV_PARAM].getValue() > 0.5f;
		int saved = 0;
		for (int k = 0; k < stems::NUM_STEMS; k++) {
			if (which >= 0 && which != k)
				continue;
			const Audio& b = p->stems->s[k];
			long a = std::max(0L, (long) std::llround(p->loop.start() - p->stems->from));
			long e = std::min((long) b.frames(), (long) std::llround(p->loop.end() - p->stems->from));
			if (e - a < 64)
				continue;
			Audio o;
			o.sr = b.sr;
			o.L.assign(b.L.begin() + a, b.L.begin() + e);
			o.R.assign((b.R.empty() ? b.L : b.R).begin() + a, (b.R.empty() ? b.L : b.R).begin() + e);
			if (rev)
				std::reverse(o.L.begin(), o.L.end()), std::reverse(o.R.begin(), o.R.end());
			std::string path = system::join(dir, base + string::f(" %.0fbpm %s.wav", bpm, string::lowercase(stems::STEM_NAMES[k]).c_str()));
			if (writeWav(path, o, 0, o.frames(), 24))
				saved++;
		}
		setStatus(saved ? string::f("SAVED %d STEM%s · KEEP › STEMS", saved, saved > 1 ? "S" : "") : "SAVING FAILED");
	}

	// ---------------------------------------------------------------- the loop for GENRA CHOP (worker)
	/** Keeps the playing loop ready for GENRA CHOP as WAV (the record's tempo; the stems as mixed; REVERSE as it plays)
	 *  and a JSON with its name, tempo, key and chords: written a moment after a change. */
	void chopStep(double now) {
		Play* p = alive.empty() ? nullptr : alive.back().get();
		if (!p)
			return;
		std::string key = string::f("%p/%d", (void*) p, params[REV_PARAM].getValue() > 0.5f ? 1 : 0);
		if (p->stems)
			for (int k = 0; k < stems::NUM_STEMS; k++)
				key += string::f("/%.2f", stemTarget(k));
		if (key != chopKey) {
			chopKey = key;
			chopWriteAt = now + 0.8;
		}
		if (chopWriteAt < 0 || now < chopWriteAt)
			return;
		chopWriteAt = -1;
		const Rec& r = *p->rec;
		const Audio& a = r.audio;
		long s0 = std::max(0L, (long) std::llround(p->loop.start())), s1 = std::min((long) a.frames(), (long) std::llround(p->loop.end()));
		if (s1 - s0 < 256)
			return;
		Audio o;
		o.sr = a.sr;
		o.L.assign(s1 - s0, 0.f), o.R.assign(s1 - s0, 0.f);
		for (long i = s0; i < s1; i++) {
			Tap t;
			t.clear(p->stems ? stems::NUM_STEMS : 1);
			tapAt(p, (double) i, 1.f, t);
			float l, rr, xl[stems::NUM_STEMS], xr[stems::NUM_STEMS];
			mixTap(t, l, rr, xl, xr, nullptr);
			o.L[i - s0] = l, o.R[i - s0] = rr;
		}
		if (params[REV_PARAM].getValue() > 0.5f)
			std::reverse(o.L.begin(), o.L.end()), std::reverse(o.R.begin(), o.R.end());
		std::string dir = chopDir();
		system::createDirectories(dir);
		std::string tmp = system::join(dir, "loop.tmp.wav"), wav = system::join(dir, "loop.wav");
		if (!writeWav(tmp, o, 0, o.frames(), 24))
			return;
		system::remove(wav);
		system::rename(tmp, wav);
		// what GENRA CHOP may want to know (it finds the key and chords itself, too)
		json_t* j = json_object();
		json_object_set_new(j, "artist", json_string(r.meta.artist.c_str()));
		json_object_set_new(j, "title", json_string(r.meta.title.c_str()));
		json_object_set_new(j, "bpm", json_real(p->loop.bpm(a.sr)));
		json_object_set_new(j, "bars", json_integer(p->loop.bars));
		json_object_set_new(j, "key", json_string(keyName(r.an.key).c_str()));
		json_object_set_new(j, "stems", json_boolean((bool) p->stems));
		json_t* ch = json_array();
		for (int b = 0; b < p->loop.bars; b++) {
			int rb = (size_t) (4 * b) < p->loop.beatPos.size() ? r.an.barAt(p->loop.beatPos[4 * b] + 64) : -1;
			json_array_append_new(ch, json_string(rb >= 0 && rb < (int) r.an.barChord.size() ? chordName(r.an.barChord[rb]).c_str() : ""));
		}
		json_object_set_new(j, "chords", ch);
		json_dump_file(j, system::join(dir, "loop.json").c_str(), JSON_INDENT(2));
		json_decref(j);
	}

	/** STRETCH / REPITCH with PITCH: render the loop for the tempo playing now, or `bpm` (worker). */
	void stretchFor(Play* p, float bpm = -1.f) {
		int sync = (int) params[SYNC_PARAM].getValue();
		p->sync = sync;
		float s = std::round(semis() * 10.f) / 10.f, st = std::round(startBeats() * 100.f) / 100.f;
		if (bpm < 0.f)
			bpm = bpmNow.load();
		const Rec& r = *p->rec;
		double nativeLen = p->loop.length();
		double outLen = bpm > 1.f ? 4.0 * p->loop.bars * 60.0 / bpm * r.audio.sr : nativeLen;
		bool need = sync == S_STRETCH ? (std::fabs(outLen / nativeLen - 1.0) > 0.002 || std::fabs(s) > 0.05f)
		                              : sync == S_REPITCH && std::fabs(s) > 0.05f;
		p->forBpm = bpm, p->forSemis = s, p->forStart = st;
		p->stretched = Audio();
		for (int k = 0; k < stems::NUM_STEMS; k++)
			p->stemStretched[k] = Audio();
		if (!need)
			return;
		double semisAll = s;
		if (sync == S_REPITCH) // the record player's pitch plus PITCH
			semisAll += 12.0 * std::log2(nativeLen / outLen);
		if (p->stems) { // each stem on its own (they are mixed live)
			Loop ls = p->loop;
			for (double& v : ls.beatPos)
				v -= p->stems->from;
			for (int k = 0; k < stems::NUM_STEMS; k++)
				if (!renderStretched(p->stems->s[k], ls, st, outLen, semisAll, p->stemStretched[k])) {
					for (int j = 0; j < stems::NUM_STEMS; j++)
						p->stemStretched[j] = Audio(); // (then the record player, as without stretching)
					break;
				}
		} else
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
			// the PADS of the patch
			json_t* pj = nullptr;
			if (!padDir().empty()) {
				std::lock_guard<std::mutex> lk(wmx);
				std::swap(pj, padJson);
			}
			if (pj) {
				loadPads(pj);
				json_decref(pj);
			}
			padCommands();
			stemStep();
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
						setWant(find, bars, restorePlace);
						handOver(build(cur, find, bars, curPlace, curTf, curPos));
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
					curPad = -1, padActive = -1;
					setWant(find, bars, 0);
					Play* p = build(cur, find, bars, 0, curTf, curPos);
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
				if (curPad >= 0) { // a PAD plays: on with the record dug last
					if (dugRec) {
						cur = dugRec;
						curPad = -1, padActive = -1;
						setWant(find, bars, dugPlace + 1);
						handOver(build(cur, find, bars, curPlace, curTf, curPos));
						showRec(cur);
					} else
						setStatus("A PAD PLAYS · NEXT TO DIG");
				} else {
					setWant(find, bars, curPlace + 1);
					handOver(build(cur, find, bars, curPlace, curTf, curPos));
				}
			}
			if (reqBack.exchange(0) && !history.empty()) {
				Step s = history.back();
				history.pop_back();
				cur = s.rec;
				setWant(find, bars, s.placeIdx);
				if (s.pad >= 0) {
					curPad = s.pad; // (its loop comes back even if the PAD changed since)
					padActive = pads[s.pad].rec == s.rec ? s.pad : -1;
					handOver(buildFrom(cur, s.loop, s.pad));
				} else {
					curPad = -1, padActive = -1;
					// the loop as it played; the knobs take over again when one of them moves
					curFromStep = !s.loop.beatPos.empty();
					stepLoop = s.loop;
					curTf = s.tf;
					Play* p = curFromStep ? buildFrom(cur, s.loop, -1, -1.f, s.tf) : build(cur, s.find, s.bars, s.placeIdx, curTf, curPos);
					if (p && curFromStep) {
						bool fell;
						p->find = s.find, p->placeIdx = s.placeIdx;
						p->placeCount = (int) placesFor(cur->an, s.find, s.bars, s.tf, fell).size();
						p->part = s.bars == 0 ? cur->an.partOfBeat(s.loop.beat) : -1;
					}
					handOver(p);
				}
				showRec(cur);
			}
			// the record dug last (LOOP goes on with it after a PAD)
			if (cur && curPad < 0)
				dugRec = cur, dugPlace = curPlace;
			if (reqKeep.exchange(0) && cur)
				keep(*cur);
			// FIND, BARS, the tempo reading or POSITION changed: the same record, the place nearest to the one playing
			if (cur && curPad < 0) {
				float tf = tempoReading(*cur);
				// AUTO: stay with the reading playing unless the other one is clearly nearer (a wobbling clock)
				float tgt = bpmNow.load();
				if ((int) std::round(params[TIME_PARAM].getValue()) == 0 && tf != curTf && tgt > 1.f) {
					double dCur = std::fabs(std::log2(cur->an.bpm * curTf / tgt)), dNew = std::fabs(std::log2(cur->an.bpm * tf / tgt));
					if (dCur - dNew < 0.06)
						tf = curTf;
				}
				int pos = posOffset(*cur, bars);
				bool other = find != curFind || bars != curBars || tf != curTf;
				double tnow = system::getTime();
				bool moved = pos != curPos && tnow - lastPosBuild > 0.12;
				if (other || moved) {
					int idx = curPlace;
					if (other) {
						idx = 0;
						if (find == curFind) { // the place nearest to the one playing
							bool f1, f2;
							const auto& now = placesFor(cur->an, curFind, curBars, curTf, f1);
							const auto& pl = placesFor(cur->an, find, bars, tf, f2);
							if (!now.empty() && !pl.empty()) {
								int beat = now[((curPlace % (int) now.size()) + (int) now.size()) % (int) now.size()].beat;
								int best = 1 << 30;
								for (int i = 0; i < (int) pl.size(); i++)
									if (std::abs(pl[i].beat - beat) < best)
										best = std::abs(pl[i].beat - beat), idx = i;
							}
						}
					}
					lastPosBuild = tnow;
					curFind = find, curBars = bars, curPlace = idx, curTf = tf, curPos = pos;
					curFromStep = false;
					handOver(build(cur, find, bars, idx, tf, pos));
				}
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
				bool again = sync != sp->sync ||
				             (stretchy && (tempoMoved || std::fabs(s - sp->forSemis) > 0.05f || std::fabs(st - sp->forStart) > 0.005f));
				if (again) {
					Play* np = rebuild();
					if (np && curPad < 0)
						np->find = curFind; // (build set the place; buildFrom keeps the PAD)
					handOver(np);
				}
			}
			chopStep(now);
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
	std::shared_ptr<Rec> dugRec; // worker
	int dugPlace = 0;
	std::string preloadQuery;
	std::string queryKey() {
		std::lock_guard<std::mutex> lq(qmx);
		return string::f("%d/%d/%d/%.1f/", (int) params[GENRE_PARAM].getValue(), (int) params[DECADE_PARAM].getValue(),
		                 (int) params[SOURCE_PARAM].getValue(), params[RARE_PARAM].getValue()) + folder;
	}

	/** What the next build is for (worker): the knobs now, the place `place`. */
	void setWant(int find, int bars, int place) {
		curFind = find, curBars = bars, curPlace = place;
		curTf = cur ? tempoReading(*cur) : 1.f;
		curPos = cur ? posOffset(*cur, bars) : 0;
		curFromStep = false;
	}
	bool curFromStep = false; // worker: BACK brought a loop back as it was
	Loop stepLoop;

	void pushHistory() {
		Step st;
		st.rec = cur, st.find = curFind, st.bars = curBars, st.placeIdx = curPlace, st.pad = curPad;
		st.tf = curTf, st.pos = curPos;
		if (!alive.empty() && alive.back()->rec == cur)
			st.loop = alive.back()->loop;
		history.push_back(st);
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
		if (id >= 0) {
			std::string d;
			try {
				d = getPatchStorageDirectory();
			}
			catch (...) {
			}
			std::lock_guard<std::mutex> lk(dirMx);
			if (d != storageDir)
				storageDir = d;
		}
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

	/** The stem model's download (UI thread starts it; a thread of its own, the module may go meanwhile). */
	void startDownload() {
		std::lock_guard<std::mutex> lk(dlMx);
		if (download && !download->done.load())
			return;
		std::shared_ptr<Download> d = std::make_shared<Download>();
		download = d;
		std::string dir = modelDir();
		std::thread([d, dir]() {
			system::createDirectories(dir);
			bool ok = true;
			for (int i = 0; i < stems::NUM_STEMS && ok; i++) {
				std::string f = system::join(dir, stems::MODEL_FILES[i]);
				if (system::isFile(f) && system::getFileSize(f) > 80000000ULL) {
					d->progress = (i + 1) / (float) stems::NUM_STEMS;
					continue;
				}
				std::string tmp = f + ".part";
				float cur = 0.f;
				std::atomic<bool> busy{true};
				// (the download reports into `cur`; a small watcher passes it on)
				std::thread watch([&]() {
					while (busy.load()) {
						d->progress = (i + std::min(1.f, std::max(0.f, cur))) / (float) stems::NUM_STEMS;
						std::this_thread::sleep_for(std::chrono::milliseconds(200));
					}
				});
				ok = network::requestDownload(stems::modelUrl(i), tmp, &cur);
				busy = false;
				watch.join();
				if (ok && system::isFile(tmp) && system::getFileSize(tmp) > 80000000ULL) {
					system::remove(f);
					system::rename(tmp, f);
				} else {
					ok = false;
					system::remove(tmp);
				}
			}
			d->ok = ok;
			if (!ok)
				d->err = "DOWNLOAD FAILED (INTERNET?)";
			d->progress = ok ? 1.f : d->progress.load();
			d->done = true;
		}).detach();
	}
	/** What the display says about the stems now ("" nothing). */
	std::string stemLine() {
		{
			std::lock_guard<std::mutex> lk(dlMx);
			if (download) {
				if (!download->done.load())
					return string::f("DOWNLOADING THE STEM MODEL %.0f %%", download->progress.load() * 100.f);
				if (!download->ok)
					return "STEM MODEL: " + download->err;
			}
		}
		int ph = stemPhase.load();
		if (ph == 1)
			return "STEMS: LOADING THE MODEL …";
		if (ph == 2)
			return string::f("STEMS %.0f %%", stemProgress.load() * 100.f);
		return "";
	}

	/** A local folder (UI thread): its own index is loaded, a scan only where it stopped or never ran. */
	void useLocalDir(const std::string& d) {
		if (d.empty())
			return;
		localDir = d;
		recentDirs.erase(std::remove(recentDirs.begin(), recentDirs.end(), d), recentDirs.end());
		recentDirs.insert(recentDirs.begin(), d);
		if (recentDirs.size() > 8)
			recentDirs.resize(8);
		{
			std::lock_guard<std::mutex> lq(qmx);
			folder.clear(); // (the folders of the other root mean nothing here)
		}
		saveSettings();
		local.start(localDir, false);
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
		// the PADS: a press or a trigger
		int padBits = 0;
		for (int i = 0; i < NUM_PADS; i++) {
			bool b = padBtn[i].process(params[PAD_PARAM + i].getValue());
			if (padIn[i].process(inputs[PAD_INPUT + i].getVoltage(), 0.1f, 1.f) && (padFull.load() >> i & 1))
				b = true;
			if (b)
				padBits |= 1 << i;
		}
		if (padBits)
			padPress.fetch_or(padBits);
		if (pressed[0] || pressed[1] || pressed[2] || pressed[3] || padBits)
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
			float nb = p && p->rec ? (float) p->nativeBpm : 100.f;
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
		float sL[stems::NUM_STEMS] = {0, 0, 0, 0}, sR[stems::NUM_STEMS] = {0, 0, 0, 0};
		// the stems' levels, smoothed
		float sk = 1.f - std::exp(-1.f / (0.005f * sr));
		for (int k = 0; k < stems::NUM_STEMS; k++) {
			float tg = stemTarget(k);
			stemGain[k] += (tg - stemGain[k]) * sk;
			bool muted = params[SMUTE_PARAM + k].getValue() > 0.5f || inputs[SMUTE_INPUT + k].getVoltage() >= 1.f;
			lights[SMUTE_LIGHT + k].setBrightness(muted ? 1.f : 0.f);
		}
		if (p && run) {
			Tap ta;
			renderPlay(p, pos16, sr, ta, true);
			mixTap(ta, outL, outR, sL, sR, stemGain);
			if (fading && fadeOut > 0.f) {
				Tap tb;
				float fl = 0, fr = 0, fsL[stems::NUM_STEMS], fsR[stems::NUM_STEMS];
				renderPlay(fading, pos16, sr, tb, false);
				mixTap(tb, fl, fr, fsL, fsR, stemGain);
				outL = outL * (1.f - fadeOut) + fl * fadeOut;
				outR = outR * (1.f - fadeOut) + fr * fadeOut;
				for (int k = 0; k < stems::NUM_STEMS; k++)
					sL[k] = sL[k] * (1.f - fadeOut) + fsL[k] * fadeOut, sR[k] = sR[k] * (1.f - fadeOut) + fsR[k] * fadeOut;
			}
			int bars = p->loop.bars;
			double ph = std::fmod(pos16 - retrigOff, 16.0 * bars);
			if (ph < 0)
				ph += 16.0 * bars;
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
		// ---- COLOR
		color.setup(sr);
		color.process(outL, outR, params[FILTER_PARAM].getValue(), params[DRIVE_PARAM].getValue(), params[CRUSH_PARAM].getValue(),
		              params[PUNCH_PARAM].getValue());
		// ---- vinyl, level
		vinyl.setup(sr);
		vinyl.process(outL, outR, params[DUST_PARAM].getValue());
		float lv = params[LEVEL_PARAM].getValue();
		float gain = lv * lv * 2.f;
		outputs[L_OUTPUT].setVoltage(clamp(outL * gain * 5.f, -11.f, 11.f));
		outputs[R_OUTPUT].setVoltage(clamp(outR * gain * 5.f, -11.f, 11.f));
		// the stems on their own: after level and MUTE, the gate, VEL and LEVEL; before EQ and COLOR
		for (int k = 0; k < stems::NUM_STEMS; k++) {
			Output& o = outputs[STEM_OUTPUT + k];
			if (!o.isConnected())
				continue;
			o.setChannels(2);
			float g5 = gateGain * vel * gain * 5.f;
			o.setVoltage(clamp(sL[k] * g5, -11.f, 11.f), 0);
			o.setVoltage(clamp(sR[k] * g5, -11.f, 11.f), 1);
		}
		// ---- lights
		float dt = args.sampleTime;
		lights[NEXT_LIGHT].setBrightnessSmooth(digging ? 0.5f + 0.5f * std::sin(blink = std::fmod(blink + dt * 12.f, 6.2832f)) : pressed[0], dt);
		lights[LOOP_LIGHT].setBrightnessSmooth(pressed[1] ? 1.f : 0.f, dt * 0.2f);
		lights[BACK_LIGHT].setBrightnessSmooth(pressed[2] ? 1.f : 0.f, dt * 0.2f);
		lights[KEEP_LIGHT].setBrightnessSmooth(keptFlash > 0.f ? 1.f : 0.f, dt);
		lights[REV_LIGHT].setBrightness(params[REV_PARAM].getValue() > 0.5f ? 1.f : 0.f);
		if (pressed[3])
			keptFlash = 0.4f;
		int full = padFull.load(), act = padActive.load();
		for (int i = 0; i < NUM_PADS; i++)
			lights[PAD_LIGHT + i].setBrightness(i == act ? 1.f : (full >> i & 1) ? 0.22f : 0.f);
		keptFlash -= dt;

	}
	float blink = 0.f, keptFlash = 0.f;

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

	/** One sample of each source: the record (n = 1), or its four stems (n = 4). */
	struct Tap {
		float l[stems::NUM_STEMS], r[stems::NUM_STEMS];
		int n = 1;
		void clear(int k) {
			n = k;
			for (int i = 0; i < stems::NUM_STEMS; i++)
				l[i] = r[i] = 0.f;
		}
	};
	/** Adds source k of a Play (the record, or stem k) at the record's position pos, times g. */
	static void tapAt(const Play* p, double pos, float g, Tap& t) {
		for (int k = 0; k < t.n; k++) {
			const Audio& b = p->stems ? p->stems->s[k] : p->rec->audio;
			double q = p->stems ? pos - p->stems->from : pos;
			t.l[k] += readAt(b.L, q) * g;
			t.r[k] += readAt(b.R.empty() ? b.L : b.R, q) * g;
		}
	}
	/** The stem's level now (knob, MUTE, gate). */
	float stemTarget(int k) {
		bool muted = params[SMUTE_PARAM + k].getValue() > 0.5f || inputs[SMUTE_INPUT + k].getVoltage() >= 1.f;
		return muted ? 0.f : params[STEM_PARAM + k].getValue();
	}
	/** A Tap mixed: the sum, and each stem after its level (gains: per stem; null: the targets). */
	void mixTap(const Tap& t, float& L, float& R, float* sL, float* sR, const float* gains) {
		L = R = 0.f;
		for (int k = 0; k < stems::NUM_STEMS; k++)
			sL[k] = sR[k] = 0.f;
		if (t.n == 1) {
			L = t.l[0], R = t.r[0];
			return;
		}
		for (int k = 0; k < t.n; k++) {
			float g = gains ? gains[k] : stemTarget(k);
			sL[k] = t.l[k] * g, sR[k] = t.r[k] * g;
			L += sL[k], R += sR[k];
		}
	}

	/** One sample of a Play at the position pos16 (in 16ths). `main`: the one that keeps the FREE state. */
	void renderPlay(Play* p, double pos16, float sr, Tap& t, bool main) {
		const Rec& r = *p->rec;
		const Audio& a = r.audio;
		int bars = p->loop.bars;
		double len16 = 16.0 * bars;
		double ph = std::fmod(pos16 - retrigOff, len16);
		if (ph < 0)
			ph += len16;
		float st = std::round(startBeats() * 100.f) / 100.f;
		float s = semis();
		bool rev = params[REV_PARAM].getValue() > 0.5f;
		if (p->sync == S_FREE) {
			// the record's own tempo, PITCH changes speed (as a record player); REVERSE: backwards
			t.clear(p->stems ? stems::NUM_STEMS : 1);
			double pitchRatio = std::pow(2.0, s / 12.0);
			double fadeS = std::max(1.0, fadeMs.load() * 0.001 * sr);
			double s0 = p->loop.srcAt(0, st), s1 = p->loop.srcAt(len16, st);
			double& fs = main ? freeSrc : freeSrcFade;
			if (fs < s0 || fs >= s1)
				fs = rev ? s1 - 1 : s0;
			double edge = std::min(fs - s0, s1 - fs) / a.sr * sr;
			float g = (float) std::min(1.0, edge / fadeS);
			tapAt(p, fs, g, t);
			fs += (rev ? -1.0 : 1.0) * a.sr / sr * pitchRatio;
			if (rev && fs < s0)
				fs = s1 - 1;
			return;
		}
		float bpm = bpmNow.load();
		double spb16 = bpm > 0.f ? 60.0 / bpm / 4.0 * sr : p->loop.length() / len16 / a.sr * sr; // engine samples per 16th
		sampleAt(p, ph, spb16, sr, st, s, p->sync, t, rev);
	}

	/** One sample at the place ph (16ths into the loop), spb16 output samples per 16th: STRETCH, REPITCH, SLICE. Keeps
	 *  no state, so the WAV export uses it too. */
	void sampleAt(const Play* p, double ph, double spb16, float sr, float st, float s, int sync, Tap& t, bool rev = false) {
		const Audio& a = p->rec->audio;
		t.clear(p->stems ? stems::NUM_STEMS : 1);
		double len16 = 16.0 * p->loop.bars;
		ph = std::fmod(ph, len16);
		if (ph < 0)
			ph += len16;
		// the seam: FADE ms at the loop's ends
		double fadeS = std::max(1.0, fadeMs.load() * 0.001 * sr);
		double toEdge = std::min(ph, len16 - ph) * spb16;
		float seam = (float) std::min(1.0, toEdge / fadeS);
		if (sync == S_SLICE) {
			// each 16th starts where it is in the record and plays on at the record's speed (PITCH: faster / slower);
			// REVERSE: the 16ths from the last to the first, each one backwards from its end
			double pitchRatio = std::pow(2.0, s / 12.0);
			int step = (int) ph;
			double into = (ph - step) * spb16; // output samples since the 16th began
			float g = (float) std::min(1.0, into / (0.002 * sr)); // a short fade in each 16th
			float gEnd = (float) std::min(1.0, (spb16 - into) / (0.002 * sr));
			g = std::min(g, std::max(0.f, gEnd));
			float gp = into < 0.002 * sr ? 1.f - g : 0.f; // the 16th before rings out under the fade in
			double src, prevSrc;
			if (rev) {
				int n16 = (int) len16;
				int rs = n16 - 1 - step;
				double dir = -a.sr / sr * pitchRatio;
				src = p->loop.srcAt(rs + 1, st) + into * dir;
				int prs = rs == n16 - 1 ? 0 : rs + 1;
				prevSrc = p->loop.srcAt(prs + 1, st) + (into + spb16) * dir;
			} else {
				src = p->loop.srcAt(step, st) + into * a.sr / sr * pitchRatio;
				prevSrc = p->loop.srcAt(step == 0 ? len16 - 1 : step - 1, st) + (into + spb16) * a.sr / sr * pitchRatio;
			}
			tapAt(p, src, g * seam, t);
			if (gp > 0.f)
				tapAt(p, prevSrc, gp * seam, t);
			return;
		}
		// STRETCH, REPITCH: the rendered loop if there is one for this tempo, else the record player
		if (rev) // the other STRETCH / REPITCH ways: the loop read from its end
			ph = std::max(0.0, len16 - ph - 1e-6);
		bool rendered = p->stems ? !p->stemStretched[0].L.empty() : !p->stretched.L.empty();
		if (rendered) {
			for (int k = 0; k < t.n; k++) {
				const Audio& b = p->stems ? p->stemStretched[k] : p->stretched;
				double idx = ph / len16 * b.frames();
				t.l[k] = readAt(b.L, idx) * seam;
				t.r[k] = readAt(b.R.empty() ? b.L : b.R, idx) * seam;
			}
			return;
		}
		tapAt(p, p->loop.srcAt(ph, st), seam, t);
	}
	double freeSrcFade = -1;
};

// ------------------------------------------------------------------------------------------------ the panel
static std::string upper(std::string s) {
	for (char& c : s)
		c = (char) std::toupper((unsigned char) c);
	return s;
}

/** The display: the whole record (its parts as coloured blocks) and the loop (its chords) on the left, the record's
 *  name, tempo, key on the right, a line of state under the picture; BEAT / BAR (POSITION) is a button in it. */
struct Display : Widget {
	Kiste* module = nullptr;
	Rect screen, info; // relative to this widget
	Rect toggleRect() const {
		float bw = mm2px(10.5f), bh = mm2px(2.6f);
		return Rect(Vec(screen.pos.x + screen.size.x - bw - mm2px(1.f), screen.pos.y + screen.size.y - bh - mm2px(0.4f)), Vec(bw, bh));
	}
	void onButton(const ButtonEvent& e) override {
		if (e.action == GLFW_PRESS && e.button == GLFW_MOUSE_BUTTON_LEFT && module && toggleRect().contains(e.pos)) {
			module->posBar = !module->posBar.load();
			e.consume(this);
			return;
		}
		Widget::onButton(e);
	}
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
		float x0 = screen.pos.x, y0 = screen.pos.y, w = screen.size.x, h = screen.size.y;
		float lineH = mm2px(2.9f);     // the line of state at the bottom
		float oh = (h - lineH) * 0.30f; // the whole record
		float px0 = x0 + 2, pw = w - 4;
		// ---- the whole record: its parts as blocks behind it, the loop's place
		if (rec && !rec->overview.empty()) {
			const Analysis& an = rec->an;
			double tot = std::max<double>(1, rec->audio.frames());
			for (int i = 0; i < an.partCount(); i++) {
				const Part& pt = an.parts[i];
				double s0 = an.beats[an.barBeat[pt.startBar]];
				int eb = an.barBeat[pt.endBar - 1] + 4;
				double s1 = eb < (int) an.beats.size() ? an.beats[eb] : tot;
				float bx0 = px0 + pw * (float) (s0 / tot), bx1 = px0 + pw * (float) (s1 / tot);
				NVGcolor c = PART_COLORS[pt.label % 6];
				c.a = 0.16f;
				nvgBeginPath(vg);
				nvgRect(vg, bx0 + 0.5f, y0 + 0.5f, std::max(1.f, bx1 - bx0 - 1.f), oh + 1);
				nvgFillColor(vg, c);
				nvgFill(vg);
				c.a = 0.9f;
				nvgBeginPath(vg);
				nvgRect(vg, bx0 + 0.5f, y0 + 0.5f, std::max(1.f, bx1 - bx0 - 1.f), 1.6f);
				nvgFillColor(vg, c);
				nvgFill(vg);
				if (bx1 - bx0 > mm2px(2.2f)) {
					std::string lab(1, (char) ('A' + pt.label % 26));
					if (pt.label == an.chorusLabel && bx1 - bx0 > mm2px(5.f))
						lab += "?";
					gui::text(vg, font, bx0 + 2.f, y0 + 7.5f, lab, 5.6f, c, NVG_ALIGN_LEFT, 0.3f);
				}
			}
			int n = (int) rec->overview.size();
			nvgBeginPath(vg);
			for (int i = 0; i < n; i++) {
				float x = px0 + pw * i / n, a = rec->overview[i] * oh * 0.42f;
				nvgMoveTo(vg, x, y0 + 2 + oh / 2 - a);
				nvgLineTo(vg, x, y0 + 2 + oh / 2 + a);
			}
			nvgStrokeColor(vg, gui::DIM);
			nvgStrokeWidth(vg, 0.6f);
			nvgStroke(vg);
			if (p) {
				float lx0 = px0 + pw * (float) (p->loop.start() / tot), lx1 = px0 + pw * (float) (p->loop.end() / tot);
				nvgBeginPath(vg);
				nvgRect(vg, lx0, y0 + 0.5f, std::max(1.5f, lx1 - lx0), oh + 2);
				NVGcolor c = gui::WHITE;
				c.a = 0.18f;
				nvgFillColor(vg, c);
				nvgFill(vg);
				nvgStrokeColor(vg, gui::WHITE);
				nvgStrokeWidth(vg, 0.6f);
				nvgStroke(vg);
			}
		}
		// ---- the loop: its wave, the bars with their chords, the play line
		float ly = y0 + oh + 5, lh = h - oh - 5 - lineH - 1;
		bool rev = module && module->params[Kiste::REV_PARAM].getValue() > 0.5f;
		if (p && !p->wave.empty() && p->stems) {
			// the stems: a lane each, a muted one faint
			static const NVGcolor SC[stems::NUM_STEMS] = {nvgRGB(0x9b, 0x7c, 0xe8), nvgRGB(0x6c, 0xc4, 0x6c), nvgRGB(0xe8, 0x7c, 0xa8),
			                                              nvgRGB(0x2e, 0xc4, 0xb6)};
			float lane = (lh - 4.f) / stems::NUM_STEMS;
			float lx = px0 + mm2px(7.f), lw = pw - mm2px(7.f);
			for (int k = 0; k < stems::NUM_STEMS; k++) {
				const std::vector<float>& wv = p->stemWave[k];
				int n = (int) wv.size();
				float cy = ly + 4.f + lane * (k + 0.5f);
				float g = module ? module->stemTarget(k) : 1.f;
				NVGcolor c = SC[k];
				c.a = g > 0.f ? 0.4f + 0.55f * std::min(1.f, g) : 0.18f;
				nvgBeginPath(vg);
				for (int i = 0; i < n; i++) {
					float x = lx + lw * i / n, a = wv[rev ? n - 1 - i : i] * lane * 0.48f;
					nvgMoveTo(vg, x, cy - a);
					nvgLineTo(vg, x, cy + a);
				}
				nvgStrokeColor(vg, c);
				nvgStrokeWidth(vg, 0.8f);
				nvgStroke(vg);
				gui::text(vg, font, px0, cy + 1.6f, stems::STEM_NAMES[k], 4.4f, c, NVG_ALIGN_LEFT, 0.2f);
			}
		} else if (p && !p->wave.empty()) {
			int n = (int) p->wave.size();
			float cy = ly + lh / 2 + 2.f;
			nvgBeginPath(vg);
			for (int i = 0; i < n; i++) {
				float x = px0 + pw * i / n, a = p->wave[rev ? n - 1 - i : i] * (lh - 6.f) * 0.48f;
				nvgMoveTo(vg, x, cy - a);
				nvgLineTo(vg, x, cy + a);
			}
			nvgStrokeColor(vg, ACC);
			nvgStrokeWidth(vg, 0.9f);
			nvgStroke(vg);
		}
		if (p && !p->wave.empty()) {
			// the bars and their chords (the record's bars the loop starts in)
			int bars = p->loop.bars;
			const Analysis& an = rec->an;
			float barW = pw / std::max(1, bars);
			for (int b = 0; b < bars; b++) {
				int bi = rev ? bars - 1 - b : b;
				float x = px0 + barW * b;
				if (b > 0) {
					nvgBeginPath(vg);
					nvgMoveTo(vg, x, ly);
					nvgLineTo(vg, x, ly + lh);
					nvgStrokeColor(vg, nvgRGBA(255, 255, 255, 40));
					nvgStrokeWidth(vg, 0.6f);
					nvgStroke(vg);
				}
				if (barW > mm2px(3.5f) && (size_t) (4 * bi) < p->loop.beatPos.size()) {
					int rb = an.barAt(p->loop.beatPos[4 * bi] + 64);
					if (rb >= 0 && rb < (int) an.barChord.size()) {
						std::string c = chordName(an.barChord[rb]);
						if (!c.empty())
							gui::text(vg, font, (p->stems && b == 0) ? px0 + mm2px(7.f) : x + 2.f, ly + 5.f, c, 5.4f, gui::TXT, NVG_ALIGN_LEFT, 0.3f);
					}
				}
			}
			float ph = module ? module->loopPhase.load() : -1.f;
			if (ph >= 0.f) {
				float x = px0 + pw * ph;
				nvgBeginPath(vg);
				nvgMoveTo(vg, x, ly);
				nvgLineTo(vg, x, ly + lh);
				nvgStrokeColor(vg, gui::WHITE);
				nvgStrokeWidth(vg, 1.f);
				nvgStroke(vg);
			}
		}
		// ---- the line of state: BARS, FIND, the tempo reading, the tempo (or the status)
		std::string line;
		if (module) {
			int bp = (int) std::round(module->params[Kiste::BARS_PARAM].getValue());
			int pa = module->padActive.load();
			if (pa >= 0)
				line = string::f("PAD %d", pa + 1);
			else {
				if (bp == 4)
					line = p && p->part >= 0 ? string::f("PART %c · %d BARS", 'A' + rec->an.parts[p->part].label % 26, p->loop.bars) : "PART";
				else {
					int bars = p ? p->loop.bars : module->barsWanted();
					line = string::f("%s%d BAR%s", bp == 0 ? "FOLLOW · " : "", bars, bars > 1 ? "S" : "");
				}
				int f = clamp((int) module->params[Kiste::FIND_PARAM].getValue(), 0, NUM_FIND - 1);
				line += std::string(" · ") + FIND_NAMES[f] + (p && p->fellBack ? " (NONE: MUSIC)" : "");
			}
			if (p && std::fabs(p->tf - 1.f) > 0.01f)
				line += p->tf < 1.f ? " · ½" : " · ×2";
			if (rec && p) {
				float b = module->bpmNow.load();
				line += b > 0.f ? string::f(" · %.0f → %.0f BPM", p->nativeBpm, b) : string::f(" · %.0f BPM", p->nativeBpm);
			}
			if (rev)
				line += " · REVERSE";
			if (p && p->stems)
				line += " · STEMS";
			if (!st.empty())
				line = st;
			else if (module->preloadReady.load())
				line += " · NEXT READY";
			std::string sl = module->stemLine();
			if (!sl.empty())
				line = sl;
			if (module->local.scanning.load())
				line = string::f("SCANNING … %d FILES", module->local.count.load()) + (st.empty() ? "" : " · " + st);
		} else
			line = "FOLLOW · 2 BARS · GROOVE · 96 → 92 BPM";
		Rect tr = toggleRect();
		nvgScissor(vg, x0, y0, tr.pos.x - x0 - 2, h);
		gui::text(vg, font, x0 + 3, y0 + h - 2.2f, upper(line), 5.2f, gui::DIM, NVG_ALIGN_LEFT, 0.5f);
		nvgResetScissor(vg);
		// ---- BEAT / BAR
		{
			bool bar = module ? module->posBar.load() : true;
			nvgBeginPath(vg);
			nvgRoundedRect(vg, tr.pos.x, tr.pos.y, tr.size.x, tr.size.y, mm2px(0.6f));
			nvgFillColor(vg, nvgRGB(0x15, 0x17, 0x1c));
			nvgFill(vg);
			nvgStrokeColor(vg, nvgRGB(0x2c, 0x2e, 0x36));
			nvgStrokeWidth(vg, 0.6f);
			nvgStroke(vg);
			float hw = tr.size.x / 2;
			nvgBeginPath(vg);
			nvgRoundedRect(vg, tr.pos.x + (bar ? hw : 0) + 0.6f, tr.pos.y + 0.6f, hw - 1.2f, tr.size.y - 1.2f, mm2px(0.5f));
			nvgFillColor(vg, ACC);
			nvgFill(vg);
			float ty = tr.pos.y + tr.size.y / 2 + 1.9f;
			gui::text(vg, font, tr.pos.x + hw / 2, ty, "BEAT", 5.2f, bar ? gui::TXT : nvgRGB(0x0b, 0x0c, 0x0f), NVG_ALIGN_CENTER, 0.4f);
			gui::text(vg, font, tr.pos.x + hw * 1.5f, ty, "BAR", 5.2f, bar ? nvgRGB(0x0b, 0x0c, 0x0f) : gui::TXT, NVG_ALIGN_CENTER, 0.4f);
		}
		// ---- the info: four lines
		float ix = info.pos.x + 3, iy = info.pos.y;
		std::string l1 = "KISTE", l2 = "PRESS NEXT", l3 = "", l4 = "";
		if (rec) {
			const Meta& m = rec->meta;
			l1 = m.artist.empty() ? m.title : m.artist;
			l2 = m.artist.empty() ? "" : m.title;
			if (!m.year.empty())
				l2 += (l2.empty() ? "" : " · ") + m.year;
			l3 = m.genre;
			l3 += (l3.empty() ? "" : " · ") + (m.source == "ARCHIVE" ? std::string("INTERNET ARCHIVE") : std::string("LOCAL"));
			l4 = string::f("%.0f BPM", rec->an.bpm);
			std::string k = keyName(rec->an.key);
			if (!k.empty())
				l4 += " · " + k;
			if (p && p->pad >= 0)
				l4 += string::f(" · PAD %d", p->pad + 1);
			else if (p && p->part >= 0)
				l4 += string::f(" · PART %d OF %d", p->part + 1, rec->an.partCount());
			else if (p)
				l4 += string::f(" · LOOP %d OF %d", p->placeIdx + 1, p->placeCount);
		} else if (!module)
			l1 = "THE HARMONY SEVEN", l2 = "LOVE IS A RIVER · 1974", l3 = "SOUL · INTERNET ARCHIVE", l4 = "96 BPM · A MIN · LOOP 3 OF 11";
		nvgScissor(vg, info.pos.x, info.pos.y, info.size.x, info.size.y);
		float lh4 = info.size.y / 4.f;
		gui::text(vg, font, ix, iy + lh4 * 0.85f, upper(l1), 6.4f, gui::TXT, NVG_ALIGN_LEFT, 0.6f);
		gui::text(vg, font, ix, iy + lh4 * 1.85f, upper(l2), 6.0f, ACC, NVG_ALIGN_LEFT, 0.6f);
		gui::text(vg, font, ix, iy + lh4 * 2.85f, upper(l3), 5.6f, gui::DIM, NVG_ALIGN_LEFT, 0.6f);
		gui::text(vg, font, ix, iy + lh4 * 3.8f, upper(l4), 5.6f, gui::DIM, NVG_ALIGN_LEFT, 0.6f);
		nvgResetScissor(vg);
	}
};

/** A selection field: the choice, and its title on the right if both fit (else only the choice). */
struct KField : genra_look::ParamField {
	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer == 1) {
			int t = module ? value() : 0;
			drawField(args.vg, box.size, nameOf(t), title);
		}
		ParamWidget::drawLayer(args, layer);
	}
	static void drawField(NVGcontext* vg, Vec size, std::string name, const std::string& title) {
		auto f = gui::boldFont();
		float y = size.y / 2 + 2.6f;
		float room = size.x - mm2px(2.f) - mm2px(6.f);
		auto width = [&](const std::string& s, float sz, float sp) {
			float b[4];
			nvgFontFaceId(vg, f->handle);
			nvgFontSize(vg, sz);
			nvgTextLetterSpacing(vg, sp);
			return nvgTextBounds(vg, 0, 0, s.c_str(), nullptr, b);
		};
		float nw = width(name, 7.6f, 0.9f), tw = width(title, 5.6f, 0.7f);
		while (name.size() > 1 && nw > room) {
			name.pop_back();
			nw = width(name, 7.6f, 0.9f);
		}
		gui::text(vg, f, mm2px(2.f), y, name, 7.6f, gui::TXT, NVG_ALIGN_LEFT, 0.9f);
		if (nw + tw + mm2px(1.5f) <= room)
			gui::text(vg, f, size.x - mm2px(6.f), y - 0.3f, title, 5.6f, gui::DIM, NVG_ALIGN_RIGHT, 0.7f);
	}
};

/** FOLDER: a part of the local folder (one or two levels deep), from the index - no new scan. */
struct FolderField : OpaqueWidget {
	Kiste* module = nullptr;
	std::string cur() {
		if (!module)
			return "PUNK";
		std::lock_guard<std::mutex> lq(module->qmx);
		return module->folder;
	}
	void set(const std::string& f) {
		if (!module)
			return;
		std::lock_guard<std::mutex> lq(module->qmx);
		module->folder = f;
	}
	static std::string shown(const std::string& f) {
		if (f.empty())
			return "ALL";
		std::string s = f;
		size_t i = s.find('/');
		if (i != std::string::npos)
			s = s.substr(i + 1); // the second level: its own name
		return upper(s);
	}
	void onButton(const ButtonEvent& e) override {
		if (e.action == GLFW_PRESS && e.button == GLFW_MOUSE_BUTTON_LEFT && module) {
			Kiste* m = module;
			Menu* menu = createMenu();
			menu->addChild(createMenuLabel("FOLDER (a part of the local folder)"));
			menu->addChild(createCheckMenuItem("All", "", [=]() { return cur().empty(); }, [=]() { set(""); }));
			std::vector<std::string> fl = m->local.folders();
			if (fl.empty())
				menu->addChild(createMenuLabel(m->localDir.empty() ? "No local folder (right-click › Local folder)" : "No folders yet"));
			// the first level; the second in a submenu
			for (size_t i = 0; i < fl.size(); i++) {
				const std::string top = fl[i];
				if (top.find('/') != std::string::npos)
					continue;
				std::vector<std::string> subs;
				for (size_t j = i + 1; j < fl.size() && fl[j].compare(0, top.size() + 1, top + "/") == 0; j++)
					subs.push_back(fl[j]);
				if (subs.empty())
					menu->addChild(createCheckMenuItem(top, "", [=]() { return cur() == top; }, [=]() { set(top); }));
				else
					menu->addChild(createSubmenuItem(top, cur().compare(0, top.size(), top) == 0 ? CHECKMARK_STRING : "", [=](Menu* sub) {
						sub->addChild(createCheckMenuItem("All of " + top, "", [=]() { return cur() == top; }, [=]() { set(top); }));
						for (const std::string& sf : subs)
							sub->addChild(createCheckMenuItem(sf.substr(top.size() + 1), "", [=]() { return cur() == sf; }, [=]() { set(sf); }));
					}));
			}
			e.consume(this);
			return;
		}
		OpaqueWidget::onButton(e);
	}
	void onHoverScroll(const HoverScrollEvent& e) override {
		if (module && e.scrollDelta.y != 0.f) {
			std::vector<std::string> fl = module->local.folders();
			fl.insert(fl.begin(), "");
			int i = 0;
			std::string c = cur();
			for (int k = 0; k < (int) fl.size(); k++)
				if (fl[k] == c)
					i = k;
			i = clamp(i + (e.scrollDelta.y < 0.f ? 1 : -1), 0, (int) fl.size() - 1);
			set(fl[i]);
			e.consume(this);
			return;
		}
		OpaqueWidget::onHoverScroll(e);
	}
	void draw(const DrawArgs& args) override {}
	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer == 1)
			KField::drawField(args.vg, box.size, shown(cur()), "FOLDER");
		OpaqueWidget::drawLayer(args, layer);
	}
};

/** FIND and SYNC: a bar of tabs, the chosen one filled. */
struct Tabs : ParamWidget {
	std::vector<std::string> names;
	void draw(const DrawArgs& args) override {
		NVGcontext* vg = args.vg;
		int n = (int) names.size();
		int sel = getParamQuantity() ? (int) std::round(getParamQuantity()->getValue()) : 0;
		float seg = box.size.x / n, pad = mm2px(0.4f);
		auto font = gui::boldFont();
		// the frame (covers the field drawn on the panel)
		nvgBeginPath(vg);
		nvgRoundedRect(vg, 0, 0, box.size.x, box.size.y, mm2px(0.9f));
		nvgFillColor(vg, nvgRGB(0x0b, 0x0c, 0x0f));
		nvgFill(vg);
		for (int i = 0; i < n; i++) {
			bool on = i == sel;
			nvgBeginPath(vg);
			nvgRoundedRect(vg, i * seg + pad, pad, seg - 2 * pad, box.size.y - 2 * pad, mm2px(1.f));
			nvgFillColor(vg, on ? ACC : nvgRGB(0x15, 0x17, 0x1c));
			nvgFill(vg);
			nvgStrokeColor(vg, on ? ACC : nvgRGB(0x2c, 0x2e, 0x36));
			nvgStrokeWidth(vg, mm2px(0.25f));
			nvgStroke(vg);
			gui::text(vg, font, i * seg + seg / 2, box.size.y / 2 + mm2px(0.6f), names[i], mm2px(1.9f),
			          on ? nvgRGB(0x0b, 0x0c, 0x0f) : gui::TXT, NVG_ALIGN_CENTER, mm2px(0.3f));
		}
	}
	void onButton(const ButtonEvent& e) override {
		if (e.action == GLFW_PRESS && e.button == GLFW_MOUSE_BUTTON_LEFT && getParamQuantity()) {
			int n = (int) names.size();
			int i = clamp((int) (e.pos.x / box.size.x * n), 0, n - 1);
			ParamQuantity* q = getParamQuantity();
			float old = q->getValue();
			q->setValue((float) i);
			if (old != (float) i) {
				history::ParamChange* h = new history::ParamChange;
				h->name = "change " + q->name;
				h->moduleId = q->module->id;
				h->paramId = q->paramId;
				h->oldValue = old;
				h->newValue = (float) i;
				APP->history->push(h);
			}
			e.consume(this);
			return;
		}
		ParamWidget::onButton(e);
	}
};

template <int R, int G, int B>
using Btn = VCVLightBezel<gui::AccentLight<R, G, B>>;

/** A PAD: press it (empty: keep the loop playing; full: play it), right-click for more. */
struct PadButton : VCVLightBezel<gui::AccentLight<0x2e, 0xc4, 0xb6>> {
	Kiste* kiste = nullptr;
	int pad = 0;
	void appendContextMenu(Menu* menu) override {
		Kiste* m = kiste;
		if (!m)
			return;
		int i = pad;
		bool full = m->padFull.load() >> i & 1;
		std::string title;
		{
			std::lock_guard<std::mutex> lk(m->smx);
			title = m->padTitle[i];
		}
		menu->addChild(new MenuSeparator);
		menu->addChild(createMenuLabel(full ? title : "Empty"));
		auto cmd = [=](int what) {
			std::lock_guard<std::mutex> lk(m->wmx);
			m->padCmds.push_back({what, i});
			m->wcv.notify_all();
		};
		menu->addChild(createMenuItem(full ? "Keep the loop playing here instead" : "Keep the loop playing here", "",
		                              [=]() { cmd(Kiste::PC_SAVE); }));
		if (full) {
			menu->addChild(createMenuItem("Save the loop as WAV, raw (KEEP › Loops)", "", [=]() { cmd(Kiste::PC_RAW); }));
			menu->addChild(createMenuItem("Save the loop as WAV, as heard (KEEP › Loops)", "", [=]() { cmd(Kiste::PC_FX); }));
			menu->addChild(createMenuItem("Clear", "", [=]() { cmd(Kiste::PC_CLEAR); }));
		}
	}
};
template <int R, int G, int B>
using Latch = VCVLightBezelLatch<gui::AccentLight<R, G, B>>;

/** A stem's MUTE; right-click: save the stem as WAV. */
struct StemMute : VCVLightBezelLatch<gui::AccentLight<0x2e, 0xc4, 0xb6>> {
	Kiste* kiste = nullptr;
	int stem = 0;
	void appendContextMenu(Menu* menu) override {
		Kiste* m = kiste;
		if (!m)
			return;
		int k = stem;
		menu->addChild(new MenuSeparator);
		menu->addChild(createMenuItem(string::f("Save %s as WAV (KEEP › Stems)", stems::STEM_NAMES[k]), "", [=]() {
			std::lock_guard<std::mutex> lk(m->wmx);
			m->stemCmds.push_back(k);
			m->wcv.notify_all();
		}));
		menu->addChild(createMenuItem("Save all four stems as WAV", "", [=]() {
			std::lock_guard<std::mutex> lk(m->wmx);
			m->stemCmds.push_back(-1);
			m->wcv.notify_all();
		}));
	}
};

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
		field(L::FIND, Kiste::FIND_PARAM, NUM_FIND, "FIND", [](int i) { return std::string(FIND_NAMES[i]); }, module);
		tabs(L::TIME, Kiste::TIME_PARAM, {"AUTO", "½", "1×", "×2"}, module);
		tabs(L::SYNC, Kiste::SYNC_PARAM, {"STRETCH", "REPITCH", "SLICE", "FREE"}, module);
		addParam(createParamCentered<GSmallKnob>(P(L::POS), module, Kiste::POS_PARAM));
		addParam(createParamCentered<GSmallKnob>(P(L::BARSK), module, Kiste::BARS_PARAM));
		addParam(createLightParamCentered<Latch<0x2e, 0xc4, 0xb6>>(P(L::REV), module, Kiste::REV_PARAM, Kiste::REV_LIGHT));
		const float* padAt[NUM_PADS] = {L::PAD1, L::PAD2, L::PAD3, L::PAD4, L::PAD5, L::PAD6, L::PAD7, L::PAD8};
		for (int i = 0; i < NUM_PADS; i++) {
			PadButton* b = createLightParamCentered<PadButton>(P(padAt[i]), module, Kiste::PAD_PARAM + i, Kiste::PAD_LIGHT + i);
			b->kiste = module;
			b->pad = i;
			addParam(b);
		}

		field(L::GENRE, Kiste::GENRE_PARAM, NUM_GENRES, "GENRE", [](int i) { return std::string(GENRE_NAMES[i]); }, module);
		field(L::DECADE, Kiste::DECADE_PARAM, NUM_DECADES, "DECADE", [](int i) { return decadeName(i); }, module);
		field(L::SOURCE, Kiste::SOURCE_PARAM, 3, "SOURCE", [](int i) { return std::string(SOURCE_NAMES[i]); }, module);
		FolderField* ff = createWidget<FolderField>(Vec());
		box(ff, L::FOLDER);
		ff->module = module;
		addChild(ff);

		addParam(createParamCentered<GSmallKnob>(P(L::RARE), module, Kiste::RARE_PARAM));
		addParam(createParamCentered<GSmallKnob>(P(L::FILTER), module, Kiste::FILTER_PARAM));
		addParam(createParamCentered<GSmallKnob>(P(L::DRIVE), module, Kiste::DRIVE_PARAM));
		addParam(createParamCentered<GSmallKnob>(P(L::CRUSH), module, Kiste::CRUSH_PARAM));
		addParam(createParamCentered<GSmallKnob>(P(L::PUNCH), module, Kiste::PUNCH_PARAM));
		const float* stemKnob[4] = {L::SDR, L::SBS, L::SVO, L::SOT};
		const float* stemMute[4] = {L::MDR, L::MBS, L::MVO, L::MOT};
		for (int k = 0; k < stems::NUM_STEMS; k++) {
			addParam(createParamCentered<GKnob>(P(stemKnob[k]), module, Kiste::STEM_PARAM + k));
			StemMute* b = createLightParamCentered<StemMute>(P(stemMute[k]), module, Kiste::SMUTE_PARAM + k, Kiste::SMUTE_LIGHT + k);
			b->kiste = module;
			b->stem = k;
			addParam(b);
		}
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

		const std::pair<const float*, int> ins[] = {
		    {L::GATE, Kiste::GATE_INPUT},       {L::VEL, Kiste::VEL_INPUT},     {L::CLOCK, Kiste::CLOCK_INPUT},
		    {L::RESET, Kiste::RESET_INPUT},     {L::RETRIG, Kiste::RETRIG_INPUT}, {L::NEXT_IN, Kiste::NEXT_INPUT},
		    {L::LOOP_IN, Kiste::LOOP_INPUT},    {L::START_IN, Kiste::START_INPUT}, {L::PITCH_IN, Kiste::PITCH_INPUT},
		    {L::KLOW_IN, Kiste::KLOW_INPUT},    {L::KMID_IN, Kiste::KMID_INPUT}, {L::KHIGH_IN, Kiste::KHIGH_INPUT},
		    {L::PI1, Kiste::PAD_INPUT + 0},     {L::PI2, Kiste::PAD_INPUT + 1}, {L::PI3, Kiste::PAD_INPUT + 2},
		    {L::PI4, Kiste::PAD_INPUT + 3},     {L::PI5, Kiste::PAD_INPUT + 4}, {L::PI6, Kiste::PAD_INPUT + 5},
		    {L::PI7, Kiste::PAD_INPUT + 6},     {L::PI8, Kiste::PAD_INPUT + 7}, {L::POS_IN, Kiste::POS_INPUT},
		    {L::MDR_IN, Kiste::SMUTE_INPUT + 0}, {L::MBS_IN, Kiste::SMUTE_INPUT + 1}, {L::MVO_IN, Kiste::SMUTE_INPUT + 2},
		    {L::MOT_IN, Kiste::SMUTE_INPUT + 3}};
		for (const auto& in : ins)
			addInput(createInputCentered<PJ301MPort>(P(in.first), module, in.second));
		addOutput(createOutputCentered<PJ301MPort>(P(L::OUT_L), module, Kiste::L_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(P(L::OUT_R), module, Kiste::R_OUTPUT));
		const float* stemOut[4] = {L::O_DR, L::O_BS, L::O_VO, L::O_OT};
		for (int k = 0; k < stems::NUM_STEMS; k++)
			addOutput(createOutputCentered<PJ301MPort>(P(stemOut[k]), module, Kiste::STEM_OUTPUT + k));
	}

	void tabs(const float* f, int id, std::vector<std::string> names, Kiste* module) {
		Tabs* t = createParam<Tabs>(Vec(), module, id);
		t->box.pos = mm2px(Vec(f[0], f[1]));
		t->box.size = mm2px(Vec(f[2], f[3]));
		t->names = names;
		addParam(t);
	}
	void field(const float* f, int id, int n, const std::string& title, std::function<std::string(int)> name, Kiste* module) {
		KField* pf = createParam<KField>(Vec(), module, id);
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
		menu->addChild(createSubmenuItem("Local folder", m->localDir.empty() ? "not chosen" : system::getFilename(m->localDir), [=](Menu* sub) {
			sub->addChild(createMenuItem("Choose a folder …", "", [=]() {
				char* p = osdialog_file(OSDIALOG_OPEN_DIR, m->localDir.empty() ? nullptr : m->localDir.c_str(), nullptr, nullptr);
				if (p) {
					m->useLocalDir(p);
					std::free(p);
				}
			}));
			if (!m->recentDirs.empty()) {
				sub->addChild(new MenuSeparator);
				sub->addChild(createMenuLabel("Chosen before (each keeps its index: no new scan)"));
				for (const std::string& d : m->recentDirs)
					sub->addChild(createCheckMenuItem(d, "", [=]() { return m->localDir == d; }, [=]() { m->useLocalDir(d); }));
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
		menu->addChild(createMenuLabel("STEMS (Demucs v4, fine-tuned)"));
		bool have = stems::modelPresent(Kiste::modelDir());
		if (!have)
			menu->addChild(createMenuItem("Download the stem model (340 MB, once)", "", [=]() { m->startDownload(); }));
		else {
			menu->addChild(createMenuItem("Split this loop now", m->stemPhase.load() ? "running …" : "", [=]() {
				m->reqStems = true;
				m->wcv.notify_all();
			}));
			menu->addChild(createMenuItem("Save all four stems as WAV (KEEP › Stems)", "", [=]() {
				std::lock_guard<std::mutex> lk(m->wmx);
				m->stemCmds.push_back(-1);
				m->wcv.notify_all();
			}));
		}
		menu->addChild(createMenuLabel(have ? "The model is there; turning a STEMS knob or MUTE splits the loop"
		                                    : "Then turning a STEMS knob or MUTE splits the loop playing"));
		menu->addChild(new MenuSeparator);
		menu->addChild(createMenuLabel("GENRA CHOP"));
		menu->addChild(createMenuLabel("The loop playing is ready for GENRA CHOP:"));
		menu->addChild(createMenuLabel("there right-click › Receive the loop from KISTE"));
		menu->addChild(new MenuSeparator);
		menu->addChild(createMenuLabel("PADS"));
		menu->addChild(createSubmenuItem("Clear all pads", "", [=](Menu* sub) {
			sub->addChild(createMenuItem("Yes, clear all 8 pads", "", [=]() {
				std::lock_guard<std::mutex> lk(m->wmx);
				for (int i = 0; i < NUM_PADS; i++)
					m->padCmds.push_back({Kiste::PC_CLEAR, i});
				m->wcv.notify_all();
			}));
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
