// SPDX-License-Identifier: GPL-3.0-only
// HIRN (17 Dec 2026, draft 3: 22 Dec 2026): a small AI next to GENRA CHOP that learns from your decisions only and
// suggests the next step. No sound analysis, no MIDI files fed in beforehand. It learns from the modules in the patch:
//   GENRA CHOP  style, BPM, sample folder, LOCK / NEW ALL; the patterns kept (LOCK, LIKE)
//   KISTE       the songs kept (KEEP, on a PAD, playing on), their genre, their tempo against the project's
//   SCHLAG      the samples kept on each track, RND ALL kept or undone
//   BREAK       the loops kept and their tempo against the project's, /2 and x2 (2.2.0)
// 2.2.0 (23 Dec 2026): the kinds of GENRA CHOP's tracks per style (set with SUGGEST), the chop track's patterns, and the
// kind HIRN of GENRA CHOP 2.43: HIRN hands it the patterns kept in the style playing, GENRA CHOP builds lines from them.
// What it learned is in Rack's user folder (Brain.hpp), the same for every patch; FORGET (hold) clears it. Panel:
// Project-2501 entwuerfe/hirn/hirn_entwurf3.png, 14 HP, light and dark.
// A plugin of its own: it reads the modules' saved state once a second (dataToJson; the key "hirn" says that a module
// understands HIRN, GENRA CHOP 2.42.0 on) and asks them through dataFromJson({"hirnDo": …}); GENRA CHOP's style, BPM and
// NEW ALL go through its parameters as with MIDI-MAP.
#include <rack.hpp>
#include <osdialog.h>
#include "Brain.hpp"
#include "Crate.hpp"

using namespace rack;

Plugin* pluginInstance;

#include <set>

namespace hirn {

// GENRA CHOP's parameter ids (as MAP-X: shared/src/mapx/MapX.cpp)
static const int C_BPM = 0, C_BTN = 16, C_FLD = C_BTN + 27;
static const int C_LOCK = C_BTN + 9, C_NEWALL = C_BTN + 14, C_ERA = C_FLD + 0, C_STYLE = C_FLD + 1;

/** The style's place in its era (GENRA CHOP's STYLE field lists only the era's styles) and how many the era has. */
static void inEra(int s, int& idx, int& n) {
	idx = 0, n = 0;
	for (int i = 0; i < NUM_STYLES; i++)
		if (STYLES[i].era == STYLES[s].era) {
			if (i < s)
				idx++;
			n++;
		}
}

struct Pick {
	int style = -1;
	float bpm = 0.f;
};

// ---------------------------------------------------------------- the module
struct Hirn : Module {
	enum ParamId {
		LEARN_PARAM, LIKE_PARAM, SKIP_PARAM, FORGET_PARAM, TASTE_PARAM,
		WSTYLE_PARAM, WBPM_PARAM, WFOLDER_PARAM, WPATT_PARAM, UNDO_PARAM, SUGG_PARAM, // (WBPM, WFOLDER: 2.0.0's, not used)
		WLOOP_PARAM, WKIT_PARAM, WBREAK_PARAM, // 2.1.0
		PARAMS_LEN
	};
	enum InputId { LEARN_INPUT, LIKE_INPUT, SKIP_INPUT, SUGG_INPUT, TASTE_INPUT, INPUTS_LEN };
	enum OutputId { OUTPUTS_LEN };
	enum LightId { LIGHTS_LEN };

	dsp::SchmittTrigger trig[4];
	std::atomic<int> req[4]; // the jacks' triggers for the UI thread: LEARN, LIKE, SKIP, SUGG
	int look = 0;            // 0 auto (Rack: Use dark panels), 1 light, 2 dark

	Hirn() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configSwitch(LEARN_PARAM, 0.f, 1.f, 1.f, "LEARN: HIRN watches your decisions (GENRA CHOP, KISTE, SCHLAG, BREAK)", {"Off", "On"});
		configButton(LIKE_PARAM, "LIKE: this one is good");
		configButton(SKIP_PARAM, "SKIP: not this - and the next suggestion");
		configButton(FORGET_PARAM, "FORGET (hold 2 s): everything learned goes");
		configParam(TASTE_PARAM, 0.f, 1.f, 0.35f, "TASTE (left: as you mostly do it, right: more surprise)", " %", 0.f, 100.f);
		configSwitch(WSTYLE_PARAM, 0.f, 1.f, 1.f, "STYLE: SUGGEST changes the style, with the tempo you like in it", {"Off", "On"});
		configParam(WBPM_PARAM, 0.f, 1.f, 1.f, "(not used)");
		configParam(WFOLDER_PARAM, 0.f, 1.f, 1.f, "(not used)");
		configSwitch(WPATT_PARAM, 0.f, 1.f, 0.f, "PATT: SUGGEST makes a new pattern (NEW ALL) with the tracks' kinds you like in the style, also with drums, basslines and melodies you kept", {"Off", "On"});
		configSwitch(WLOOP_PARAM, 0.f, 1.f, 1.f, "LOOP: SUGGEST lets KISTE fetch a loop that fits (its kind as chosen in KISTE)", {"Off", "On"});
		configSwitch(WKIT_PARAM, 0.f, 1.f, 1.f, "KIT: SUGGEST puts samples into SCHLAG (from the whole folder of each kind)", {"Off", "On"});
		configSwitch(WBREAK_PARAM, 0.f, 1.f, 0.f, "BREAK: SUGGEST loads a loop that fits into BREAK (from Drum Loops and Breaks)", {"Off", "On"});
		configButton(UNDO_PARAM, "UNDO: back to before the suggestion");
		configButton(SUGG_PARAM, "SUGGEST: the next suggestion, for what is lit");
		configInput(LEARN_INPUT, "LEARN on / off (trigger)");
		configInput(LIKE_INPUT, "LIKE (trigger)");
		configInput(SKIP_INPUT, "SKIP (trigger)");
		configInput(SUGG_INPUT, "SUGGEST (trigger)");
		configInput(TASTE_INPUT, "TASTE (0..10 V, added)");
		for (auto& r : req)
			r.store(0);
	}
	void process(const ProcessArgs& args) override {
		const int in[4] = {LEARN_INPUT, LIKE_INPUT, SKIP_INPUT, SUGG_INPUT};
		for (int i = 0; i < 4; i++)
			if (trig[i].process(inputs[in[i]].getVoltage(), 0.1f, 1.f))
				req[i].fetch_add(1);
	}
	float taste() {
		float t = params[TASTE_PARAM].getValue();
		if (inputs[TASTE_INPUT].isConnected())
			t += inputs[TASTE_INPUT].getVoltage() / 10.f;
		return clamp(t, 0.f, 1.f);
	}
	json_t* dataToJson() override {
		json_t* r = json_object();
		json_object_set_new(r, "look", json_integer(look));
		return r;
	}
	void dataFromJson(json_t* r) override {
		if (json_t* j = json_object_get(r, "look"))
			look = clamp((int) json_integer_value(j), 0, 2);
	}
};

// ---------------------------------------------------------------- the look (Draft 1)
struct Pal {
	NVGcolor cas, top, sec, edge, graph, cream, red, ink, dim, lcd, lcdink, btn, btnink, knob, plate, platet, acc;
};
static const Pal LIGHT = {nvgRGB(0xd8, 0xd1, 0xbf), nvgRGB(0xcb, 0xc4, 0xb1), nvgRGB(0xcd, 0xc6, 0xb3), nvgRGB(0xa9, 0xa2, 0x90),
                          nvgRGB(0x3b, 0x3a, 0x38), nvgRGB(0xec, 0xe7, 0xda), nvgRGB(0xc8, 0x31, 0x2b), nvgRGB(0x3b, 0x3a, 0x38),
                          nvgRGB(0x77, 0x73, 0x6a), nvgRGB(0xa9, 0xb9, 0x8c), nvgRGB(0x2c, 0x33, 0x20), nvgRGB(0xb9, 0xb4, 0xa6),
                          nvgRGB(0x3b, 0x3a, 0x38), nvgRGB(0x2a, 0x29, 0x28), nvgRGB(0xc8, 0x31, 0x2b), nvgRGB(0xec, 0xe7, 0xda),
                          nvgRGB(0xc8, 0x31, 0x2b)};
static const Pal DARK = {nvgRGB(0x1b, 0x1c, 0x20), nvgRGB(0x14, 0x15, 0x18), nvgRGB(0x24, 0x26, 0x2b), nvgRGB(0x3a, 0x3d, 0x44),
                         nvgRGB(0x0e, 0x0f, 0x11), nvgRGB(0xe6, 0xe7, 0xec), nvgRGB(0xff, 0x4a, 0x4a), nvgRGB(0xd8, 0xda, 0xe0),
                         nvgRGB(0x8a, 0x8d, 0x96), nvgRGB(0x0b, 0x0c, 0x0e), nvgRGB(0x7e, 0xf0, 0xc8), nvgRGB(0xc9, 0xcc, 0xd3),
                         nvgRGB(0x1b, 0x1c, 0x20), nvgRGB(0x0e, 0x0f, 0x11), nvgRGB(0xff, 0x4a, 0x4a), nvgRGB(0x1b, 0x1c, 0x20),
                         nvgRGB(0xff, 0x4a, 0x4a)};
static bool darkOf(Hirn* m) {
	int l = m ? m->look : 0;
	return l == 2 || (l == 0 && settings::preferDarkPanels);
}
static const Pal& pal(Hirn* m) { return darkOf(m) ? DARK : LIGHT; }
static const float PW = 14 * 5.08f;

static std::shared_ptr<window::Font> font() { return APP->window->loadFont(asset::system("res/fonts/Nunito-Bold.ttf")); }
static void text(NVGcontext* vg, float xmm, float ymm, const std::string& s, float sizeMm, NVGcolor c, int align = NVG_ALIGN_CENTER,
                 float spMm = 0.15f) {
	auto f = font();
	if (!f || f->handle < 0 || s.empty())
		return;
	nvgFontFaceId(vg, f->handle);
	nvgFontSize(vg, mm2px(sizeMm) * 1.36f); // (the font's cap height to the em)
	nvgTextLetterSpacing(vg, mm2px(spMm));
	nvgTextAlign(vg, align | NVG_ALIGN_BASELINE);
	nvgFillColor(vg, c);
	nvgText(vg, mm2px(xmm), mm2px(ymm), s.c_str(), nullptr);
}
/** The text cut (…) to a width in mm. */
static std::string fit(NVGcontext* vg, std::string s, float sizeMm, float widthMm, float spMm = 0.1f) {
	auto f = font();
	if (!f || f->handle < 0)
		return s;
	nvgFontFaceId(vg, f->handle);
	nvgFontSize(vg, mm2px(sizeMm) * 1.36f);
	nvgTextLetterSpacing(vg, mm2px(spMm));
	nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
	auto wide = [&](const std::string& t) { return nvgTextBounds(vg, 0, 0, t.c_str(), nullptr, nullptr) > mm2px(widthMm); };
	if (!wide(s))
		return s;
	while (!s.empty() && wide(s + "…")) {
		do
			s.pop_back();
		while (!s.empty() && ((unsigned char) s.back() & 0xc0) == 0x80); // (whole UTF-8 letters)
		if (!s.empty() && ((unsigned char) s.back() & 0xc0) == 0xc0)
			s.pop_back();
	}
	return s + "…";
}
static void rect(NVGcontext* vg, float x, float y, float w, float h, NVGcolor c, float r = 0.f) {
	nvgBeginPath(vg);
	nvgRoundedRect(vg, mm2px(x), mm2px(y), mm2px(w), mm2px(h), mm2px(r));
	nvgFillColor(vg, c);
	nvgFill(vg);
}

/** A button of the panel: a lit rectangle with its name (latch or momentary, by the parameter). */
struct HButton : app::ParamWidget {
	std::string label;
	bool latch = false, red = false;
	bool held = false;
	void onButton(const ButtonEvent& e) override {
		if (e.button != GLFW_MOUSE_BUTTON_LEFT || !getParamQuantity())
			return ParamWidget::onButton(e);
		engine::ParamQuantity* pq = getParamQuantity();
		if (e.action == GLFW_PRESS) {
			if (latch)
				pq->setValue(pq->getValue() > 0.5f ? 0.f : 1.f);
			else
				pq->setValue(1.f);
			held = true;
			e.consume(this);
		} else if (e.action == GLFW_RELEASE) {
			if (!latch)
				pq->setValue(0.f);
			held = false;
		}
	}
	void onDragEnd(const DragEndEvent& e) override {
		if (!latch && getParamQuantity())
			getParamQuantity()->setValue(0.f);
		held = false;
	}
	void draw(const DrawArgs& args) override {
		Hirn* m = dynamic_cast<Hirn*>(module);
		const Pal& P = pal(m);
		bool lit = getParamQuantity() && getParamQuantity()->getValue() > 0.5f;
		NVGcolor bg = red || lit ? P.acc : P.btn;
		if (red && !lit)
			bg = P.red;
		nvgBeginPath(args.vg);
		nvgRoundedRect(args.vg, 0, 0, box.size.x, box.size.y, mm2px(0.8f));
		nvgFillColor(args.vg, bg);
		nvgFill(args.vg);
		if (held && !latch) {
			nvgFillColor(args.vg, nvgRGBA(255, 255, 255, 60));
			nvgFill(args.vg);
		}
		auto f = font();
		if (f && f->handle >= 0) {
			nvgFontFaceId(args.vg, f->handle);
			nvgFontSize(args.vg, mm2px(2.0f) * 1.36f);
			nvgTextLetterSpacing(args.vg, mm2px(0.1f));
			nvgTextAlign(args.vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
			nvgFillColor(args.vg, red || lit ? P.cream : P.btnink);
			nvgText(args.vg, box.size.x / 2, box.size.y / 2 + 1, label.c_str(), nullptr);
		}
	}
};

struct HirnWidget;

/** The face: everything printed, the display (HIRN's state). */
struct Face : widget::TransparentWidget {
	HirnWidget* w = nullptr;
	void draw(const DrawArgs& args) override;
};

/** Another module HIRN works with: found by its slug, its saved state read once a second. */
struct Peer {
	const char* slug;
	int64_t id = -1;
	json_t* j = nullptr; // its state as last read
	bool knows = false;  // it understands "hirnDo"
	Peer(const char* s) : slug(s) {}
	~Peer() { drop(); }
	void drop() {
		if (j)
			json_decref(j);
		j = nullptr, knows = false;
	}
	Module* get() {
		Module* m = id >= 0 ? APP->engine->getModule(id) : nullptr;
		if (!m && id >= 0)
			id = -1, drop();
		return m;
	}
	void find() {
		if (get())
			return;
		for (int64_t i : APP->engine->getModuleIds()) {
			Module* x = APP->engine->getModule(i);
			if (x && x->model && x->model->slug == slug && x->model->plugin && x->model->plugin->slug.compare(0, 5, "Genra") == 0) {
				id = i;
				return;
			}
		}
	}
	bool read() {
		Module* m = get();
		drop();
		if (!m)
			return false;
		j = m->dataToJson();
		knows = j && json_object_get(j, "hirn");
		return j;
	}
	float info(const char* k) { return j ? numb(json_object_get(j, "hirn"), k) : 0.f; }
	/** Asks the module for something (takes the reference). */
	void ask(json_t* what) {
		Module* m = get();
		if (m && knows) {
			json_t* r = json_object();
			json_object_set(r, "hirnDo", what);
			m->dataFromJson(r);
			json_decref(r);
		}
		json_decref(what);
	}
};

struct HirnWidget : ModuleWidget {
	Hirn* hm = nullptr;
	Brain brain;
	Crate crate;
	Pick next;               // what SUGGEST gives (shown as NEXT)
	bool nextValid = false;
	Peer pChop{"GenraChop"}, pKiste{"Kiste"}, pSchlag{"Schlag"}, pBreak{"GenraChopBreak"};
	// GENRA CHOP
	int curStyle = -1;
	float curBpm = 0.f;
	std::string curFolder;
	double stateSince = 0, lastPoll = -10, lastSave = 0, lastHabit = 0;
	int stStyle = -1;
	float stBpm = 0.f;
	std::string stFolder;
	int locks = -1; // the tracks locked (-1: not read yet)
	bool prevLock = false, prevNew = false, prevLike = false, prevSkip = false, prevSugg = false, prevUndo = false;
	// KISTE, SCHLAG, BREAK: what plays there and for how long (only while the music runs)
	struct Watch {
		std::string file;
		int style = -1;     // GENRA CHOP's style meanwhile
		bool moved = false; // the style changed under it: leaving soon says nothing against it
		double t = 0, tick = 0;
	};
	Watch wKiste, wBreak, wTrack[8];
	int stKept = -1, stRolls = -1, stUndos = 0;
	std::set<std::string> padSongs;
	bool padsRead = false;
	double rollAt = -1;
	std::vector<std::pair<int, std::string>> rolled; // RND ALL's samples: track, file
	double forgetFrom = -1;
	std::string note;
	double noteAt = -10;
	// a suggestion in steps (GENRA CHOP's fields take a moment): ERA, STYLE, BPM, NEW ALL, the patterns, the others
	struct Job {
		int step = -1;
		double at = 0;
		Pick p;
		bool sty = false, patt = false, loop = false, kit = false, brk = false, undo = false;
	} job;
	struct Undo {
		bool ok = false, loop = false;
		int style = -1;
		float bpm = 0;
		json_t *chop = nullptr, *schlag = nullptr, *brk = nullptr; // the modules' states before
		void clear() {
			for (json_t** x : {&chop, &schlag, &brk}) {
				if (*x)
					json_decref(*x);
				*x = nullptr;
			}
			ok = loop = false;
		}
		~Undo() { clear(); }
	} undo;
	bool wantSchlagUndo = false, wantBreakUndo = false;
	double releaseNewAt = -1;

	HirnWidget(Hirn* module) {
		setModule(module);
		hm = module;
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Hirn.svg")));
		Face* f = new Face;
		f->w = this;
		f->box.size = box.size;
		addChild(f);
		auto btn = [&](float x, float y, float w, float h, int id, const char* l, bool latch, bool red = false) {
			HButton* b = createParam<HButton>(mm2px(Vec(x - w / 2, y - h / 2)), module, id);
			b->box.size = mm2px(Vec(w, h));
			b->label = l, b->latch = latch, b->red = red;
			addParam(b);
		};
		float xs[4];
		for (int i = 0; i < 4; i++)
			xs[i] = 3 + (PW - 6) * (i + 0.5f) / 4;
		btn(xs[0], 58.6f, 14.f, 6.6f, Hirn::LEARN_PARAM, "LEARN", true);
		btn(xs[1], 58.6f, 14.f, 6.6f, Hirn::LIKE_PARAM, "LIKE", false);
		btn(xs[2], 58.6f, 14.f, 6.6f, Hirn::SKIP_PARAM, "SKIP", false);
		btn(xs[3], 58.6f, 14.f, 6.6f, Hirn::FORGET_PARAM, "FORGET", false);
		addParam(createParamCentered<RoundLargeBlackKnob>(mm2px(Vec(17.f, 83.f)), module, Hirn::TASTE_PARAM));
		// draft 3: STYLE PATT / LOOP KIT / BREAK UNDO / (free) SUGGEST
		struct B {
			int i, id;
			const char* l;
			bool latch;
		};
		for (const B& b : {B{0, Hirn::WSTYLE_PARAM, "STYLE", true}, B{1, Hirn::WPATT_PARAM, "PATT", true}, B{2, Hirn::WLOOP_PARAM, "LOOP", true},
		                   B{3, Hirn::WKIT_PARAM, "KIT", true}, B{4, Hirn::WBREAK_PARAM, "BREAK", true}, B{5, Hirn::UNDO_PARAM, "UNDO", false},
		                   B{7, Hirn::SUGG_PARAM, "SUGGEST", false}})
			btn(45.f + (b.i % 2) * 14.6f, 77.8f + (b.i / 2) * 6.5f, 13.6f, 5.6f, b.id, b.l, b.latch, b.i == 7);
		float J = (PW - 8) / 5;
		const int IN[5] = {Hirn::LEARN_INPUT, Hirn::LIKE_INPUT, Hirn::SKIP_INPUT, Hirn::SUGG_INPUT, Hirn::TASTE_INPUT};
		for (int i = 0; i < 5; i++)
			addInput(createInputCentered<PJ301MPort>(mm2px(Vec(4 + J * (i + 0.5f), 107.f)), module, IN[i]));
		if (module) {
			brain.load();
			crate.start();
			lastSave = system::getTime();
		}
	}
	~HirnWidget() {
		if (hm && (brain.dirty || brain.pattDirty))
			brain.save();
		for (json_t* o : pattAsk)
			if (o)
				json_decref(o);
	}

	bool on(int id) { return hm->params[id].getValue() > 0.5f; }
	/** GENRA CHOP's style and sample (its saved state), its BPM. */
	bool readChop() {
		if (!pChop.read()) {
			curStyle = -1;
			return false;
		}
		Module* c = pChop.get();
		curStyle = clamp((int) json_integer_value(json_object_get(pChop.j, "style")), 0, NUM_STYLES - 1);
		std::string path = str(pChop.j, "sample");
		curFolder = path.empty() ? "" : system::getFilename(system::getDirectory(path));
		curBpm = c->params.size() > (size_t) C_BPM ? c->params[C_BPM].getValue() : 0.f;
		return true;
	}
	void say(const std::string& s) { note = s, noteAt = system::getTime(); }
	/** The tempo loops have to fit: GENRA CHOP's, else what is mostly used. */
	float projBpm() { return pChop.get() && curBpm > 20.f ? curBpm : brain.allN > 0.5 ? (float) (brain.allSum / brain.allN) : 90.f; }

	// ---- learning from GENRA CHOP's patterns
	/** The pattern's drums, or its bass, melody, pads and chords, as one text ("": nothing in it). */
	std::string pattText(bool drums, bool chops = false) {
		json_t* j = pChop.j;
		if (!j)
			return "";
		json_t* r = json_object();
		size_t n = 0;
		for (const char* k : chops ? std::vector<const char*>{"chops"} : drums ? std::vector<const char*>{"drums"} : std::vector<const char*>{"bass", "mel", "padEvents", "bars"})
			if (json_t* a = json_object_get(j, k)) {
				json_object_set(r, k, a);
				if (std::strcmp(k, "bars") && std::strcmp(k, "padEvents"))
					n += json_array_size(a);
			}
		for (const char* k : {"trackSettings", "voiceSettings", "chordFollow"})
			if (json_t* a = json_object_get(j, k))
				json_object_set(r, k, a);
		std::string s;
		if (n)
			if (char* t = json_dumps(r, JSON_COMPACT | JSON_REAL_PRECISION(5))) {
				s = t;
				std::free(t);
			}
		json_decref(r);
		return s;
	}
	void keepPatt(bool drums, float w) {
		if (pChop.j)
			brain.learnPatt(curStyle, pattText(drums), (int) numb(pChop.j, "keyRoot"), json_is_true(json_object_get(pChop.j, "keyMinor")), drums, w);
	}
	void keepChops(float w) { // 2.2.0: the chop track, with the sample it was made with
		if (pChop.j)
			brain.learnPatt(curStyle, pattText(false, true), (int) numb(pChop.j, "keyRoot"), json_is_true(json_object_get(pChop.j, "keyMinor")),
			                false, w, true, slashes(str(pChop.j, "sample")));
	}
	// ---- 2.2.0: the kinds of the tracks (drums, bass, melody, pads, chops), as GENRA CHOP saves them
	int stArt[5] = {-99, -99, -99, -99, -99}, artStyle = -1;
	double artAt[5] = {};
	bool artHand[5] = {}; // changed by him while the style stayed
	/** The melody's kind: its motif group (-1 AUTO, 0…), 1000: HIRN. */
	int artNow(int t) {
		static const char* const K[5] = {"groove", "bassMode", "motivSel", "padMode", "chopPat"};
		if (t == 2 && (int) numb(pChop.j, "melMode") == 4)
			return 1000;
		return (int) numb(pChop.j, K[t], t == 2 ? -1.f : 0.f);
	}
	void watchArts(bool learn, double now) {
		if (!pChop.knows || curStyle < 0)
			return;
		for (int t = 0; t < 5; t++) {
			int a = artNow(t);
			if (a != stArt[t] || artStyle != curStyle) {
				if (learn && stArt[t] != -99 && now - artAt[t] >= 8.0)
					brain.learnArt(artStyle, t, stArt[t], artHand[t] ? 2.f : 0.5f);
				artHand[t] = stArt[t] != -99 && artStyle == curStyle && job.step < 0 && now > artQuiet;
				stArt[t] = a, artAt[t] = now;
			} else if (learn && now - artAt[t] >= 90.0) { // staying with it is a vote too
				brain.learnArt(curStyle, t, a, artHand[t] ? 1.f : 0.3f);
				artAt[t] = now;
			}
		}
		artStyle = curStyle;
	}
	double artQuiet = 0; // (until then a change is HIRN's own)
	void judgeArts(float w) {
		if (pChop.knows)
			for (int t = 0; t < 5; t++)
				brain.learnArt(curStyle, t, artNow(t), w);
	}
	/** SUGGEST: the kinds he likes in the style; the locked tracks stay. */
	void askArts() {
		if (!pChop.knows)
			return;
		static const char* const K[5] = {"groove", "bassMode", "motivSel", "padMode", "chopPat"};
		int lk = (int) pChop.info("locks");
		json_t* m = json_object();
		for (int t = 0; t < 5; t++) {
			int a = lk >> t & 1 ? INT_MIN : brain.artOf(curStyle, t, hm->taste());
			if (a == INT_MIN)
				continue;
			if (t == 2) {
				json_object_set_new(m, "melMode", json_integer(a == 1000 ? 4 : 0));
				if (a != 1000)
					json_object_set_new(m, K[t], json_integer(a));
			} else
				json_object_set_new(m, K[t], json_integer(a));
		}
		artQuiet = system::getTime() + 3.0;
		if (json_object_size(m)) {
			json_t* o = json_object();
			json_object_set_new(o, "modes", m);
			json_object_set_new(o, "roll", json_integer(1));
			pChop.ask(o);
		} else
			json_decref(m);
	}
	std::string linesSent;
	int64_t linesTo = -1;
	/** The patterns kept in the style playing, for GENRA CHOP's kind HIRN (only when they changed). */
	void sendLines() {
		if (!pChop.knows || pChop.info("v") < 2.f || curStyle < 0)
			return;
		json_t *o = json_object(), *a = json_array();
		std::string sig = std::to_string(curStyle);
		for (const Brain::Patt& p : brain.patts) {
			if (p.style != styleKey(curStyle) || p.w <= 0.f)
				continue;
			json_error_t err;
			json_t* js = json_loads(p.js.c_str(), 0, &err);
			if (!js)
				continue;
			json_t* i = json_object();
			json_object_set_new(i, "p", js);
			json_object_set_new(i, "w", json_real(p.w));
			json_object_set_new(i, "kind", json_integer(p.kind()));
			json_object_set_new(i, "root", json_integer(p.root));
			json_object_set_new(i, "minor", json_boolean(p.minor));
			json_object_set_new(i, "sample", json_string(p.sample.c_str()));
			json_array_append_new(a, i);
			sig += string::f("|%d %.1f %zu", p.kind(), p.w, std::hash<std::string>()(p.js));
		}
		json_object_set_new(o, "style", json_integer(curStyle));
		json_object_set_new(o, "lines", a);
		if (sig == linesSent && linesTo == pChop.id) {
			json_decref(o);
			return;
		}
		linesSent = sig, linesTo = pChop.id;
		pChop.ask(o);
	}
	std::string pattBefore[2]; // drums, harmony: before the suggestion
	/** A pattern kept in this style (as a new reference), in the key playing now; nullptr: none. */
	json_t* recall(int style, bool drums, int root, bool minor) {
		std::vector<const Brain::Patt*> v;
		std::vector<float> w;
		const std::string& now = pattBefore[drums ? 0 : 1]; // (not the one that played: SUGGEST would change nothing)
		for (const Brain::Patt& p : brain.patts)
			if (p.drums == drums && !p.chops && p.style == styleKey(style) && p.w > 0.f && (drums || p.minor == minor) && p.js != now)
				v.push_back(&p), w.push_back(p.w);
		int i = pickBy(w, 0.6f + 2.f * hm->taste());
		if (i < 0)
			return nullptr;
		json_error_t err;
		json_t* r = json_loads(v[i]->js.c_str(), 0, &err);
		if (!r || drums)
			return r;
		int d = ((root - v[i]->root) % 12 + 12) % 12;
		if (d > 6)
			d -= 12;
		size_t n;
		json_t* e;
		auto move = [&](json_t* a, size_t k) {
			int x = (int) json_number_value(json_array_get(a, k));
			if (x >= 0)
				json_array_set_new(a, k, json_integer(clamp(x + d, 0, 127)));
		};
		for (const char* k : {"bass", "mel"})
			json_array_foreach(json_object_get(r, k), n, e) move(e, 1);
		json_array_foreach(json_object_get(r, "padEvents"), n, e) {
			for (size_t k = 1; k <= 4; k++)
				move(e, k);
		}
		json_array_foreach(json_object_get(r, "bars"), n, e) {
			int x = (int) json_number_value(json_array_get(e, 0));
			if (x >= 0)
				json_array_set_new(e, 0, json_integer((x + d + 12) % 12));
		}
		return r;
	}

	// ---- learning from KISTE, SCHLAG and BREAK, once a second
	/** The time `file` has played; true: it was there for 8 s or more and is gone now, or it stays (a vote each 90 s). */
	template <typename F>
	void watch(Watch& w, const std::string& file, bool run, float dt, F vote) {
		if (file != w.file || curStyle != w.style) {
			if (!w.file.empty() && (w.t >= 8.0 || (w.t > 0.5 && file != w.file && !w.moved)))
				vote(w.style, w.file, w.t >= 8.0 ? 1.f + (float) std::min(2.0, w.t / 120.0) : 0.f);
			w.moved = file == w.file;
			w.file = file, w.style = curStyle, w.t = w.tick = 0;
			return;
		}
		if (!run || file.empty())
			return;
		w.t += dt, w.tick += dt;
		if (w.tick >= 90.0) {
			w.tick = 0;
			vote(curStyle, file, 0.5f);
		}
	}
	/** A loop's tempo: as its name (or its folder's) says, else as the module found it (it may read 170 as 85). */
	static float loopBpm(const std::string& file, float found, bool* said = nullptr) {
		bool sure = false;
		float b = nameBpm(system::getStem(file), sure);
		if (!sure)
			b = nameBpm(system::getFilename(system::getDirectory(file)), sure);
		if (said)
			*said = sure;
		return sure ? b : found;
	}
	Brain::Loop loopNow() {
		Brain::Loop l;
		if (!pKiste.j)
			return l;
		l.file = slashes(str(pKiste.j, "file")), l.title = str(pKiste.j, "title"), l.genre = str(pKiste.j, "genre");
		l.local = str(pKiste.j, "source") != "ARCHIVE";
		l.bpm = loopBpm(l.file, pKiste.info("bpm")), l.bars = (int) pKiste.info("bars"), l.find = (int) pKiste.info("find");
		return l;
	}
	Brain::Loop kLast; // KISTE's loop as it was a second ago (its file is gone when the vote comes)
	std::string trackFile(int t) {
		json_t* o = json_array_get(json_object_get(pSchlag.j, "tracks"), t);
		std::string b = str(o, "base"), f = slashes(str(o, "folderAbs"));
		return b.empty() || f.empty() ? "" : f + "/" + b;
	}
	void pollOthers(bool learn, float dt) {
		bool chopRuns = !pChop.j || json_is_true(json_object_get(pChop.j, "running"));
		for (Peer* p : {&pKiste, &pSchlag, &pBreak}) {
			p->find();
			p->read();
		}
		if (pChop.j)
			crate.addRoot(str(json_object_get(pChop.j, "hirn"), "root"));
		if (pKiste.knows) {
			Brain::Loop l = loopNow();
			float proj = l.proj = projBpm();
			watch(wKiste, l.file, learn && pKiste.info("run") > 0.5f, dt, [&](int st, const std::string& f, float w) {
				Brain::Loop x = f == l.file ? l : kLast;
				x.file = f;
				if (w > 0.f)
					brain.learnRatio(st, x.bpm, x.proj > 0.f ? x.proj : proj, w);
				if (learn)
					brain.learnLoop(st, x, w > 0.f ? w : -0.3f); // on after a moment: not quite
			});
			int kept = (int) pKiste.info("kept");
			if (learn && stKept >= 0 && kept > stKept)
				brain.learnLoop(curStyle, l, 3.f);
			stKept = kept;
			std::set<std::string> songs;
			size_t i;
			json_t* o;
			json_array_foreach(json_object_get(pKiste.j, "pads"), i, o) {
				std::string s = slashes(str(o, "song"));
				if (!s.empty())
					songs.insert(s);
				if (learn && padsRead && !s.empty() && !padSongs.count(s)) { // a loop put on a PAD
					Brain::Loop x = l;
					if (x.file != s)
						x = Brain::Loop(), x.file = s, x.local = true;
					x.bpm = numb(o, "bpm", x.bpm), x.bars = (int) numb(o, "bars", x.bars);
					brain.learnLoop(curStyle, x, 2.f);
					brain.learnRatio(curStyle, x.bpm, proj, 1.f);
				}
			}
			padSongs = songs, padsRead = true;
			kLast = l;
		}
		if (pSchlag.knows) {
			crate.addRoot(str(json_object_get(pSchlag.j, "hirn"), "root"));
			for (int t = 0; t < 8; t++) {
				crate.setHint(t, str(json_array_get(json_object_get(pSchlag.j, "tracks"), t), "folderAbs"));
				watch(wTrack[t], trackFile(t), learn && chopRuns, dt, [&](int st, const std::string& f, float w) {
					if (learn && w > 0.f)
						brain.learnSample(st, t, f, w);
				});
			}
			// RND ALL kept for 15 s: good; UNDO after it: not quite
			int rolls = (int) pSchlag.info("rolls"), undos = (int) pSchlag.info("undos");
			double now = system::getTime();
			auto voteRoll = [&](float w) {
				if (learn)
					for (auto& x : rolled)
						brain.learnSample(curStyle, x.first, x.second, w);
				rolled.clear(), rollAt = -1;
			};
			if (stRolls >= 0 && undos > stUndos && rollAt >= 0)
				voteRoll(-0.4f);
			if (stRolls >= 0 && rolls > stRolls) {
				if (rollAt >= 0)
					voteRoll(-0.15f); // rolled on
				for (int t = 0; t < 8; t++) {
					json_t* o = json_array_get(json_object_get(pSchlag.j, "tracks"), t);
					std::string dir = slashes(str(o, "folderAbs"));
					size_t i;
					json_t* n;
					json_array_foreach(json_object_get(o, "names"), i, n) {
						if (i < 12 && json_is_string(n))
							rolled.push_back({t, dir + "/" + json_string_value(n)});
					}
				}
				rollAt = now;
			} else if (rollAt >= 0 && now - rollAt > 15.0)
				voteRoll(0.4f);
			stRolls = rolls, stUndos = undos;
		}
		if (pBreak.knows) {
			std::string f = slashes(str(pBreak.j, "path"));
			crate.addRoot(str(json_object_get(pBreak.j, "hirn"), "root"));
			for (int k : {K_DLOOPS, K_BREAKS})
				crate.setHint(k, f.empty() ? "" : system::getDirectory(f));
			// how fast it plays against the project: its own tempo, or with WARP on what /2 and x2 make of it. A loop measured
			// at the project's tempo without BPM in its name says nothing (BREAK reads 170 as 85)
			bool said = false;
			float found = pBreak.info("bpm"), real = loopBpm(f, found, &said), mul = pBreak.info("mul"), proj = projBpm();
			bool warp = pBreak.info("warp") > 0.5f && mul > 0.1f && found > 20.f;
			float b = warp ? proj * (real / found) / mul : real;
			bool tells = said || (warp && std::fabs(mul - 1.f) > 0.01f) || std::fabs(std::log2(std::max(1.f, b) / proj)) > 0.6f;
			if (!tells)
				b = 0.f;
			watch(wBreak, f, learn && chopRuns, dt, [&](int st, const std::string& x, float w) {
				if (!learn || w <= 0.f)
					return;
				brain.learnBreak(st, x, w);
				brain.learnRatio(st, x == f ? b : bLast, x == f ? proj : bProj, w, true);
			});
			// /2 or x2 pressed on the loop playing, and left so for 8 s: that is how he wants it in this style
			double now = system::getTime();
			if (f != mulFile || warp != mulWarp)
				mulFile = f, mulWas = mul, mulAt = -1, mulWarp = warp;
			else if (std::fabs(mul - mulWas) > 0.01f)
				mulWas = mul, mulAt = now > artQuiet ? now : -1;
			else if (mulAt >= 0 && now - mulAt >= 8.0) {
				mulAt = -1;
				if (learn && warp)
					brain.learnRatio(curStyle, proj * (real / found) / mul, proj, 2.f, true);
			}
			bLast = b, bProj = proj;
		}
	}
	std::string mulFile;
	float mulWas = 1.f;
	double mulAt = -1;
	bool mulWarp = false;
	float bLast = 0.f, bProj = 0.f; // BREAK's loop's tempo and the project's a second ago
	/** LIKE / SKIP for what plays in the other modules (SKIP: only what SUGGEST may change). */
	void judgeOthers(bool like) {
		Brain::Loop l = loopNow();
		if (pKiste.knows && (like || on(Hirn::WLOOP_PARAM))) {
			brain.learnLoop(curStyle, l, like ? 2.f : -1.f);
			if (like)
				brain.learnRatio(curStyle, l.bpm, projBpm(), 1.f);
		}
		if (pSchlag.knows && (like || on(Hirn::WKIT_PARAM)))
			for (int t = 0; t < 8; t++)
				brain.learnSample(curStyle, t, trackFile(t), like ? 1.5f : -0.6f);
		if (pBreak.knows && (like || on(Hirn::WBREAK_PARAM)))
			brain.learnBreak(curStyle, str(pBreak.j, "path"), like ? 2.f : -1.f);
		if (like)
			keepPatt(true, 2.f), keepPatt(false, 2.f), keepChops(2.f), judgeArts(1.5f);
		else if (on(Hirn::WPATT_PARAM) || on(Hirn::WSTYLE_PARAM))
			judgeArts(-0.4f);
	}

	// ---- the suggestion
	Pick think() {
		float t = hm->taste();
		float T = 0.35f + 2.2f * t; // TASTE: the temperature
		Pick p;
		std::vector<float> w(NUM_STYLES);
		float sum = 0.f;
		for (int i = 0; i < NUM_STYLES; i++) {
			float x = std::max(0.f, brain.styleW[i]) + 0.15f;
			w[i] = std::pow(x, 1.f / T);
			if (i == curStyle)
				w[i] *= 0.25f; // something else than what plays
			sum += w[i];
		}
		float r = random::uniform() * sum;
		p.style = NUM_STYLES - 1;
		for (int i = 0; i < NUM_STYLES; i++) {
			r -= w[i];
			if (r <= 0.f) {
				p.style = i;
				break;
			}
		}
		p.bpm = std::round(brain.bpmOf(p.style) + random::normal() * (1.5f + 8.f * t));
		return p;
	}
	void param(Module* c, int id, float v) {
		if (c && id < (int) c->params.size())
			c->params[id].setValue(v);
	}
	/** GENRA CHOP's fields react to a change of their parameter: a hair different each time, so it is always one. */
	float nudge(float v) {
		static bool odd = false;
		odd = !odd;
		return clamp(v + (odd ? 0.0004f : -0.0004f), 0.f, 1.f);
	}
	void apply(const Pick& p) {
		undo.clear();
		job = Job();
		bool c = pChop.get() && pChop.j;
		job.sty = c && on(Hirn::WSTYLE_PARAM) && p.style >= 0;
		job.patt = c && on(Hirn::WPATT_PARAM);
		job.loop = on(Hirn::WLOOP_PARAM) && pKiste.get();
		job.kit = on(Hirn::WKIT_PARAM) && pSchlag.get();
		job.brk = on(Hirn::WBREAK_PARAM) && pBreak.get();
		if (!job.sty && !job.patt && !job.loop && !job.kit && !job.brk) {
			say(c || pKiste.get() || pSchlag.get() || pBreak.get() ? "NOTHING TO SUGGEST - LIGHT ONE" : "NO GENRA CHOP IN THE RACK");
			return;
		}
		if ((job.loop && !pKiste.knows) || (job.kit && !pSchlag.knows) || (job.brk && !pBreak.knows))
			say("LOOP KIT BREAK: GENRA CHOP 2.42 NEEDED");
		// UNDO goes back for all of it: the states before
		pChop.read(), pSchlag.read(), pBreak.read();
		undo.ok = true, undo.style = curStyle, undo.bpm = curBpm;
		if (job.sty || job.patt)
			undo.chop = json_incref(pChop.j);
		pattBefore[0] = pattText(true), pattBefore[1] = pattText(false);
		if (job.kit && pSchlag.knows)
			undo.schlag = json_incref(pSchlag.j);
		if (job.brk && pBreak.knows)
			undo.brk = json_incref(pBreak.j);
		undo.loop = job.loop && pKiste.knows && !str(pKiste.j, "file").empty();
		job.p = p;
		job.step = 0;
		job.at = system::getTime();
	}
	/** A song of a folder, any level down (a random way down). */
	static std::string anySong(std::string dir) {
		for (int lev = 0; lev < 6; lev++) {
			std::vector<std::string> es, songs, subs;
			try {
				es = system::getEntries(dir);
			}
			catch (std::exception&) {
				return "";
			}
			for (const std::string& e : es) {
				std::string x = string::lowercase(system::getExtension(e));
				if (x == ".wav" || x == ".mp3" || x == ".flac" || x == ".ogg")
					songs.push_back(e);
				else if (x.empty() || x.size() > 5)
					subs.push_back(e);
			}
			if (!songs.empty() && (subs.empty() || random::uniform() < 0.5f))
				return slashes(songs[random::u32() % songs.size()]);
			if (subs.empty())
				return "";
			dir = subs[random::u32() % subs.size()];
			if (!Crate::isDir(dir))
				return "";
		}
		return "";
	}
	void askKiste() {
		Module* k = pKiste.get();
		if (!k || !pKiste.knows)
			return;
		float t = hm->taste(), bpm = projBpm();
		bool habit = random::uniform() < 0.05f + 0.85f * (1.f - t);
		std::array<float, 3> ra = brain.ratioOf(curStyle, {{0.f, 1.f, 0.f}});
		json_t* o = json_object();
		json_object_set_new(o, "bpm", json_real(bpm));
		json_t* rs = json_array();
		static const float R[3] = {0.5f, 1.f, 2.f};
		// half and double time as he does it: once in a style is an accident, more is a habit
		int first = 1;
		for (int i : {0, 2})
			if (ra[i] >= 1.f && random::uniform() < ra[i] / (ra[0] + ra[1] + ra[2]))
				first = i;
		json_array_append_new(rs, json_real(R[first]));
		for (int i = 0; i < 3; i++)
			if (i != first && ra[i] >= 1.f && !(first == 1 && i != 1))
				json_array_append_new(rs, json_real(R[i]));
		json_object_set_new(o, "ratios", rs);
		// KISTE's ids: GENRE 5, DECADE 6, SOURCE 8. What it is set to stays; only where it says ALL HIRN has a say.
		auto pv = [&](int id) { return id < (int) k->params.size() ? (int) std::round(k->params[id].getValue()) : 0; };
		bool anyGenre = pv(5) == 0;
		bool free = anyGenre && pv(6) == 0 && str(pKiste.j, "folder").empty() && str(pKiste.j, "pickDir").empty() && pv(8) != 0;
		json_t* fs = json_array();
		std::string now = slashes(str(pKiste.j, "file"));
		if (free) {
			std::vector<std::string> f;
			if (habit) {
				std::vector<const Brain::Loop*> v;
				std::vector<float> w;
				for (const Brain::Loop& l : brain.loops)
					if (l.style == styleKey(curStyle) && l.w > 0.f && l.local && l.file != now)
						v.push_back(&l), w.push_back(l.w);
				for (int n = 0; n < 3; n++) {
					int i = pickBy(w, 0.6f + 2.f * t);
					if (i < 0)
						break;
					w[i] = 0.f;
					if (random::uniform() < 0.35f && Crate::isFile(v[i]->file))
						f.push_back(v[i]->file); // the song itself again
					else
						f.push_back(anySong(system::getDirectory(v[i]->file))); // one beside it
				}
			}
			std::string own;
			{
				std::lock_guard<std::mutex> lk(crate.mx);
				own = crate.setDir[K_LOOPS]; // (only if he set one)
			}
			if (!own.empty())
				for (int n = 0; n < 3; n++)
					f.insert(random::uniform() < 0.5f ? f.begin() : f.end(), anySong(own));
			for (const std::string& x : f)
				if (!x.empty() && x != now)
					json_array_append_new(fs, json_string(x.c_str()));
		}
		json_object_set_new(o, "files", fs);
		if (anyGenre && habit) {
			auto g = brain.genres.find(styleKey(curStyle));
			if (g != brain.genres.end()) {
				std::vector<std::string> v;
				std::vector<float> w;
				for (auto& x : g->second)
					v.push_back(x.first), w.push_back(x.second);
				int i = pickBy(w, 0.6f + 2.f * t);
				if (i >= 0)
					json_object_set_new(o, "genre", json_string(v[i].c_str()));
			}
		}
		pKiste.ask(o);
	}
	void askCrate() {
		Crate::Ask a;
		a.taste = hm->taste(), a.bpm = projBpm();
		a.ratio = brain.ratioOf(curStyle, {{0.f, 1.f, 1.f}}, true); // (double time as good as the same from the start: 2.2.0)
		if (job.kit && pSchlag.knows) {
			a.kit = 0xff;
			for (int t = 0; t < 8; t++) {
				auto it = brain.kits.find(Brain::kitKey(curStyle, t));
				if (it != brain.kits.end())
					a.liked[t] = it->second;
				a.now[t] = trackFile(t);
			}
		}
		if (job.brk && pBreak.knows) {
			a.brk = true, a.nowBreak = str(pBreak.j, "path");
			auto it = brain.breaks.find(styleKey(curStyle));
			if (it != brain.breaks.end())
				a.likedBreaks = it->second;
		}
		if (a.kit || a.brk) {
			askedKit = a.kit, askedBrk = a.brk;
			crate.request(a);
		}
	}
	bool askedKit = false, askedBrk = false;
	void takeCrate() {
		Crate::Answer r;
		if (!crate.take(r) || (!askedKit && !askedBrk))
			return;
		std::string s;
		if (askedKit) {
			json_t *o = json_object(), *ts = json_array();
			std::string pack;
			for (int t = 0; t < 8; t++)
				if (!r.file[t].empty()) {
					json_array_append_new(ts, json_pack("{s:i,s:s}", "t", t, "file", r.file[t].c_str()));
					if (pack.empty())
						pack = system::getFilename(system::getDirectory(r.file[t]));
				}
			bool any = json_array_size(ts) > 0;
			json_object_set_new(o, "tracks", ts);
			if (any)
				pSchlag.ask(o), wantSchlagUndo = true;
			else
				json_decref(o);
			s = any ? "KIT · " + pack : crate.scanning ? "KIT: READING THE FOLDERS" : "KIT: SET THE FOLDERS (RIGHT-CLICK)";
		}
		if (askedBrk) {
			if (!r.brk.empty()) {
				// 2.2.0: he plays double time in this style: a slow loop gets WARP and /2 (UNDO takes both back)
				std::array<float, 3> ra = brain.ratioOf(curStyle, {{0.f, 0.f, 0.f}}, true);
				bool dbl = ra[2] >= 1.f && random::uniform() < ra[2] / (ra[0] + ra[1] + ra[2]);
				bool said = false;
				float real = nameBpm(system::getStem(r.brk), said);
				if (!said) {
					float d = nameBpm(system::getFilename(system::getDirectory(r.brk)), said);
					if (said)
						real = d;
				}
				pBreak.ask(json_pack("{s:s,s:f,s:i}", "file", r.brk.c_str(), "real", (double) real, "double", dbl ? 1 : 0));
				artQuiet = system::getTime() + 6.0;
				wantBreakUndo = true;
			}
			s += (s.empty() ? "" : "  ") + (!r.brk.empty() ? "BREAK · " + system::getStem(r.brk) : std::string(crate.scanning ? "BREAK: READING THE FOLDERS" : "BREAK: NONE FITS"));
		}
		say(s);
	}
	void jobStep() {
		if (job.step < 0)
			return;
		double now = system::getTime();
		if (now < job.at)
			return;
		Module* c = pChop.get();
		if (!c && (job.sty || job.patt)) {
			job.step = -1;
			return;
		}
		const Pick& p = job.p;
		switch (job.step) {
			case 0: // ERA
				if (job.sty && (curStyle < 0 || STYLES[curStyle].era != STYLES[p.style].era))
					param(c, C_ERA, nudge((float) STYLES[p.style].era / (NUM_ERAS - 1)));
				job.step = 1, job.at = now + (job.sty ? 0.5 : 0.0);
				break;
			case 1: { // STYLE in the era
				if (job.sty) {
					int idx, n;
					inEra(p.style, idx, n);
					if (n > 1)
						param(c, C_STYLE, nudge((float) idx / (n - 1)));
				}
				job.step = 2, job.at = now + (job.sty ? 0.5 : 0.0);
				break;
			}
			case 2: // the tempo he likes in it (after the style: it sets its own)
				if (job.sty && p.bpm > 20.f)
					param(c, C_BPM, p.bpm);
				job.step = 3, job.at = now + 0.1;
				break;
			case 3:
				if ((job.sty || job.patt) && !job.undo) { // the kinds he likes in it, and what the kind HIRN builds from
					readChop();
					sendLines();
					askArts();
				}
				if (job.patt && !job.undo) {
					param(c, C_NEWALL, 1.f);
					releaseNewAt = now + 0.06;
				}
				job.step = 4, job.at = now + (job.patt ? 0.4 : 0.1);
				break;
			case 4: { // the patterns kept (PATT), or the one before (UNDO)
				readChop();
				if (job.undo) {
					if (undo.chop && pChop.knows) {
						json_t* o = json_object();
						json_object_set(o, "pattern", undo.chop);
						json_object_set(o, "modes", undo.chop);
						json_object_set_new(o, "mask", json_integer(63));
						pChop.ask(o);
					}
				} else if (job.patt && pChop.knows) {
					int lk = (int) pChop.info("locks");
					float mem = 0.1f + 0.8f * (1.f - hm->taste());
					int root = (int) numb(pChop.j, "keyRoot");
					bool minor = json_is_true(json_object_get(pChop.j, "keyMinor"));
					json_t* d = !(lk & 1) && random::uniform() < mem ? recall(curStyle, true, root, minor) : nullptr;
					json_t* h = !(lk & 14) && !json_is_true(json_object_get(pChop.j, "lockChords")) && random::uniform() < mem
					                ? recall(curStyle, false, root, minor) : nullptr;
					for (int i = 0; i < 2; i++)
						if (json_t* x = i ? h : d) {
							json_t* o = json_object();
							json_object_set_new(o, "pattern", x);
							json_object_set_new(o, "mask", json_integer(i ? 2 | 4 | 8 | 32 : 1));
							pattAsk[i] = o;
						}
				}
				job.step = 5, job.at = now + (job.undo ? 0.3 : 0.0);
				break;
			}
			case 5: // one after the other (the pattern goes through GENRA CHOP's audio thread)
				for (json_t*& o : pattAsk)
					if (o) {
						pChop.ask(o);
						o = nullptr;
						job.at = now + 0.15;
						return;
					}
				job.step = 6;
				break;
			case 6: {
				job.step = -1;
				if (job.undo) {
					breakBack();
					undo.clear();
					break;
				}
				std::string s = "NOW ";
				if (job.sty)
					s += string::uppercase(STYLES[p.style].shortName) + string::f(" · %.0f BPM", p.bpm);
				if (job.patt)
					s += std::string(job.sty ? " · " : "") + "PATT";
				if (job.sty || job.patt)
					say(s);
				if (job.loop) {
					askKiste();
					if (!job.sty && !job.patt)
						say("KISTE LOOKS FOR A LOOP");
				}
				if (job.kit || job.brk)
					askCrate();
				break;
			}
		}
	}
	json_t* pattAsk[2] = {nullptr, nullptr};
	/** UNDO, last: a new style makes BREAK write a new pattern, so its own comes back after it. */
	void breakBack() {
		if (undo.brk && wantBreakUndo)
			if (Module* b = pBreak.get()) { // BREAK as it was, its pattern and slots too (as a preset; its MIDI input stays)
				json_t *d = json_copy(undo.brk), *r = json_object();
				json_object_del(d, "midi");
				json_object_set_new(r, "plugin", json_string(b->model->plugin->slug.c_str()));
				json_object_set_new(r, "model", json_string(b->model->slug.c_str()));
				json_object_set_new(r, "data", d);
				APP->engine->moduleFromJson(b, r);
				json_decref(r);
			}
		wantBreakUndo = false;
	}
	void doUndo() {
		if (!undo.ok || job.step >= 0) {
			if (!undo.ok)
				say("NOTHING TO UNDO");
			return;
		}
		undo.ok = false;
		askedKit = askedBrk = false; // (an answer still on its way is not taken)
		if (undo.loop)
			pKiste.ask(json_pack("{s:b}", "back", 1));
		if (undo.schlag && wantSchlagUndo) { // the samples, folders and rolls; the knobs stay as they are now
			json_t *r = json_object(), *ts = json_deep_copy(json_object_get(undo.schlag, "tracks"));
			size_t i;
			json_t* t;
			json_array_foreach(ts, i, t) {
				json_object_del(t, "knobs");
				json_object_del(t, "values");
			}
			json_object_set_new(r, "tracks", ts);
			json_t* o = json_object();
			json_object_set_new(o, "restore", r);
			pSchlag.ask(o);
		}
		wantSchlagUndo = false;
		Pick p;
		p.style = undo.style, p.bpm = undo.bpm;
		bool c = undo.chop, sty = c && undo.style >= 0 && curStyle != undo.style;
		say("UNDO");
		if (!c) {
			breakBack();
			undo.clear();
			return;
		}
		job = Job();
		job.p = p, job.undo = true, job.sty = sty, job.step = 0, job.at = system::getTime();
		if (!sty && undo.bpm > 20.f)
			param(pChop.get(), C_BPM, undo.bpm);
	}

	void step() override {
		ModuleWidget::step();
		if (!hm)
			return;
		double now = system::getTime();
		Module* c = pChop.get();
		bool learn = hm->params[Hirn::LEARN_PARAM].getValue() > 0.5f;
		// the jacks
		if (hm->req[0].exchange(0) % 2)
			hm->params[Hirn::LEARN_PARAM].setValue(learn ? 0.f : 1.f);
		int likeJ = hm->req[1].exchange(0), skipJ = hm->req[2].exchange(0), suggJ = hm->req[3].exchange(0);
		// GENRA CHOP's state: once a second
		if (now - lastPoll > 1.0) {
			float dt = (float) std::min(2.0, now - lastPoll);
			lastPoll = now;
			pChop.find();
			c = pChop.get();
			readChop();
			pollOthers(learn, dt);
			if (pChop.knows) { // a track locked: its pattern is worth keeping
				int lk = (int) pChop.info("locks"), nw = locks >= 0 ? lk & ~locks : 0;
				if (learn && (nw & 1))
					keepPatt(true, 1.f);
				if (learn && (nw & 14))
					keepPatt(false, 1.f);
				if (learn && (nw & 16))
					keepChops(1.f);
				if (learn && nw)
					for (int t = 0; t < 5; t++)
						if (nw >> t & 1)
							brain.learnArt(curStyle, t, artNow(t), 1.f);
				watchArts(learn, now);
				sendLines();
				locks = lk;
			}
			if (c) {
			bool same = curStyle == stStyle && std::fabs(curBpm - stBpm) < 0.6f && curFolder == stFolder;
			if (!same) {
				// what was kept for 8 s or more counts (longer: a bit more)
				double kept = now - stateSince;
				if (learn && stStyle >= 0 && kept >= 8.0)
					brain.learn(stStyle, stBpm, stFolder, 1.f + (float) std::min(2.0, kept / 120.0));
				stStyle = curStyle, stBpm = curBpm, stFolder = curFolder;
				stateSince = now, lastHabit = now;
				nextValid = false;
			} else if (learn && curStyle >= 0 && now - lastHabit > 90.0) { // staying with it is a vote too
				lastHabit = now;
				brain.learn(curStyle, curBpm, curFolder, 0.5f);
				nextValid = false;
			}
			}
		}
		// LOCK = good, NEW ALL = not quite (GENRA CHOP's buttons)
		if (c && c->params.size() > (size_t) C_NEWALL) {
			bool lk = c->params[C_LOCK].getValue() > 0.5f, nw = c->params[C_NEWALL].getValue() > 0.5f;
			if (learn && lk && !prevLock) {
				brain.judge(curStyle, curFolder, 0.7f), nextValid = false;
				if (pChop.j && !json_is_true(json_object_get(pChop.j, "lockChords"))) // (the state before the press)
					keepPatt(false, 1.f);
			}
			if (learn && nw && !prevNew && releaseNewAt < 0)
				brain.judge(curStyle, "", -0.2f), nextValid = false;
			prevLock = lk, prevNew = nw;
		}
		if (releaseNewAt >= 0 && now >= releaseNewAt) {
			param(c, C_NEWALL, 0.f);
			releaseNewAt = -1;
		}
		// the buttons
		auto edge = [&](int id, bool& prev) {
			bool v = hm->params[id].getValue() > 0.5f;
			bool e = v && !prev;
			prev = v;
			return e;
		};
		if (edge(Hirn::LIKE_PARAM, prevLike) || likeJ) {
			readChop();
			brain.judge(curStyle, curFolder, 3.f);
			judgeOthers(true);
			nextValid = false;
			say("LIKE · " + std::string(curStyle >= 0 ? STYLES[curStyle].shortName : ""));
		}
		bool skip = edge(Hirn::SKIP_PARAM, prevSkip) || skipJ;
		if (skip) {
			brain.judge(curStyle, curFolder, -1.5f);
			judgeOthers(false);
			nextValid = false;
		}
		if (!nextValid) {
			next = think();
			nextValid = true;
		}
		if (edge(Hirn::SUGG_PARAM, prevSugg) || suggJ || skip) {
			apply(next);
			next = think();
		}
		if (edge(Hirn::UNDO_PARAM, prevUndo))
			doUndo();
		jobStep();
		takeCrate();
		// FORGET: held 2 s
		if (hm->params[Hirn::FORGET_PARAM].getValue() > 0.5f) {
			if (forgetFrom < 0)
				forgetFrom = now;
			else if (now - forgetFrom > 2.0 && forgetFrom > 0) {
				brain.clear();
				brain.save();
				nextValid = false;
				forgetFrom = 0; // (until let go)
				say("FORGOTTEN · HIRN STARTS NEW");
			}
		} else
			forgetFrom = -1;
		if (brain.dirty && now - lastSave > 5.0) {
			brain.save();
			lastSave = now;
		}
	}

	void appendContextMenu(Menu* menu) override {
		Hirn* m = hm;
		if (!m)
			return;
		menu->addChild(new MenuSeparator);
		static const char* const L[3] = {"Auto (Rack: View › Use dark panels)", "Light", "Dark"};
		menu->addChild(createSubmenuItem("Look", L[m->look], [=](Menu* sub) {
			for (int i = 0; i < 3; i++)
				sub->addChild(createCheckMenuItem(L[i], "", [=]() { return m->look == i; }, [=]() { m->look = i; }));
		}));
		menu->addChild(createSubmenuItem("Folders (KIT, BREAK, LOOP)", "", [=](Menu* sub) {
			sub->addChild(createMenuLabel("Each with all its sub folders. Not set: HIRN finds them by their names."));
			for (int k = 0; k < NUM_KINDS; k++) {
				std::string set, used;
				int n;
				{
					std::lock_guard<std::mutex> lk(crate.mx);
					set = crate.setDir[k], used = crate.shown[k], n = crate.count[k];
				}
				std::string r = !set.empty() ? set : k == K_LOOPS ? "KISTE's own" : used.empty() ? "not found" : "auto: " + used;
				if (n > 0 && k != K_LOOPS)
					r += string::f("  (%d)", n);
				sub->addChild(createSubmenuItem(KIND_NAME[k], r, [=](Menu* s2) {
					s2->addChild(createMenuItem("Choose a folder…", "", [=]() {
						std::string from = !set.empty() ? set : used;
						char* p = osdialog_file(OSDIALOG_OPEN_DIR, from.empty() ? nullptr : from.c_str(), nullptr, nullptr);
						if (p) {
							crate.setFolder(k, p);
							std::free(p);
						}
					}));
					s2->addChild(createCheckMenuItem("Find it by itself", "", [=]() { return set.empty(); }, [=]() { crate.setFolder(k, ""); }));
				}));
			}
		}));
		menu->addChild(createMenuLabel("What HIRN learned: " + system::getDirectory(Brain::path())));
	}
};

void Face::draw(const DrawArgs& args) {
	NVGcontext* vg = args.vg;
	Hirn* m = w ? w->hm : nullptr;
	const Pal& P = pal(m);
	rect(vg, 0, 0, PW, 128.5f, P.cas);
	rect(vg, 0, 0, PW, 1.6f, P.top);
	// the head
	text(vg, 4, 10.2f, "HIRN", 8.f, P.ink, NVG_ALIGN_LEFT, 0.5f);
	rect(vg, 28.f, 3.4f, 1.2f, 7.f, P.red, 0.2f);
	text(vg, 30.8f, 6.f, "GENRA CHOP", 1.8f, P.dim, NVG_ALIGN_LEFT, 0.35f);
	text(vg, 30.8f, 9.5f, "AI ASSIST", 1.8f, P.dim, NVG_ALIGN_LEFT, 0.35f);
	// the display
	rect(vg, 3, 13.f, PW - 6, 33.f, P.graph, 1.f);
	rect(vg, 4.2f, 14.2f, PW - 8.4f, 30.6f, P.lcd, 0.6f);
	NVGcolor L = P.lcdink;
	if (!w || !m) {
		text(vg, 6, 18.f, "LEARNED  1 284 MOVES", 1.9f, L, NVG_ALIGN_LEFT, 0.12f);
		text(vg, 6, 41.6f, "NEXT ▶ LO-FI · 88 BPM · LOOP KIT", 1.9f, L, NVG_ALIGN_LEFT, 0.1f);
	} else {
		const Brain& b = w->brain;
		bool learn = m->params[Hirn::LEARN_PARAM].getValue() > 0.5f;
		text(vg, 6, 18.f, string::f("LEARNED  %d MOVES", b.moves), 1.9f, L, NVG_ALIGN_LEFT, 0.12f);
		text(vg, PW - 6, 18.f, learn ? "● LEARN" : "○ PAUSE", 1.9f, L, NVG_ALIGN_RIGHT, 0.12f);
		// the four styles liked most
		std::vector<std::pair<float, int>> top;
		float tot = 0.f;
		for (int i = 0; i < NUM_STYLES; i++)
			if (b.styleW[i] > 0.f)
				top.push_back({b.styleW[i], i}), tot += b.styleW[i];
		std::sort(top.rbegin(), top.rend());
		float mx = top.empty() ? 1.f : top[0].first;
		for (int k = 0; k < 4; k++) {
			float y = 21.6f + k * 3.f;
			if (k < (int) top.size()) {
				std::string n = string::uppercase(STYLES[top[k].second].shortName);
				if (n.size() > 11)
					n = n.substr(0, 11);
				text(vg, 6, y + 1.5f, n, 1.8f, L, NVG_ALIGN_LEFT, 0.1f);
				rect(vg, 26.f, y - 0.2f, (PW - 43) * top[k].first / mx, 1.8f, L, 0.3f);
				text(vg, PW - 6, y + 1.5f, string::f("%.0f%%", 100.f * top[k].first / tot), 1.8f, L, NVG_ALIGN_RIGHT, 0.1f);
			} else if (k == 0)
				text(vg, 6, y + 1.5f, w->pChop.id >= 0 ? "PLAY - HIRN WATCHES" : "NO GENRA CHOP IN THE RACK", 1.8f, L, NVG_ALIGN_LEFT, 0.1f);
		}
		// a dashed line
		for (float x = 6; x < PW - 6; x += 1.2f)
			rect(vg, x, 34.2f, 0.6f, 0.2f, L);
		std::string l3;
		if (b.allN > 0.5) {
			double mean = b.allSum / b.allN, sd = std::sqrt(std::max(0.0, b.allSq / b.allN - mean * mean));
			l3 = string::f("BPM %.0f–%.0f", mean - sd, mean + sd);
		}
		float fw = 0.f;
		std::string fav;
		for (auto& f : b.folders)
			if (f.second > fw)
				fw = f.second, fav = f.first;
		if (!fav.empty())
			l3 += (l3.empty() ? "" : "   ") + std::string("FOLDER ") + fav;
		text(vg, 6, 37.4f, fit(vg, l3, 1.8f, PW - 12), 1.8f, L, NVG_ALIGN_LEFT, 0.1f);
		std::string l4;
		if (system::getTime() - w->noteAt < 5.0)
			l4 = w->note;
		else if (w->nextValid && w->next.style >= 0) { // NEXT: the style with its tempo, and what else SUGGEST does
			if (m->params[Hirn::WSTYLE_PARAM].getValue() > 0.5f)
				l4 = string::uppercase(STYLES[w->next.style].shortName) + string::f(" · %.0f BPM", w->next.bpm);
			std::string more;
			const std::pair<int, const char*> WH[4] = {{Hirn::WPATT_PARAM, "PATT"}, {Hirn::WLOOP_PARAM, "LOOP"}, {Hirn::WKIT_PARAM, "KIT"}, {Hirn::WBREAK_PARAM, "BREAK"}};
			for (auto& x : WH)
				if (m->params[x.first].getValue() > 0.5f)
					more += std::string(more.empty() ? "" : " ") + x.second;
			if (!more.empty())
				l4 += (l4.empty() ? "" : " · ") + more;
			if (!l4.empty())
				l4 = "NEXT ▶ " + l4;
		}
		l4 = fit(vg, l4, 1.9f, PW - 12);
		text(vg, 6, 41.6f, l4, 1.9f, L, NVG_ALIGN_LEFT, 0.1f);
	}
	// the sections
	auto section = [&](float y, float h, const char* name) {
		rect(vg, 3, y, PW - 6, h, P.sec, 1.f);
		rect(vg, 3, y, PW - 6, 5.f, P.graph, 1.f);
		rect(vg, 3, y + 2.8f, PW - 6, 2.2f, P.graph);
		nvgBeginPath(vg);
		nvgRoundedRect(vg, mm2px(3), mm2px(y), mm2px(PW - 6), mm2px(h), mm2px(1.f));
		nvgStrokeColor(vg, P.edge);
		nvgStrokeWidth(vg, mm2px(0.3f));
		nvgStroke(vg);
		text(vg, PW / 2, y + 3.6f, name, 1.8f, P.cream, NVG_ALIGN_CENTER, 0.35f);
	};
	section(48.f, 17.f, "LEARN");
	text(vg, 3 + (PW - 6) * 3.5f / 4, 63.6f, "HOLD", 1.8f, P.dim);
	section(67.f, 34.f, "SUGGEST");
	// the knob's ring, dotted
	for (int i = 0; i < 72; i++) {
		float a = i * 2.f * M_PI / 72.f;
		nvgBeginPath(vg);
		nvgMoveTo(vg, mm2px(17.f + 8.3f * std::cos(a)), mm2px(83.f + 8.3f * std::sin(a)));
		nvgLineTo(vg, mm2px(17.f + 8.9f * std::cos(a)), mm2px(83.f + 8.9f * std::sin(a)));
		nvgStrokeColor(vg, P.acc);
		nvgStrokeWidth(vg, mm2px(0.3f));
		nvgStroke(vg);
	}
	text(vg, 17.f, 95.6f, "TASTE", 2.f, P.ink);
	text(vg, 6.8f, 98.6f, "HABIT", 1.8f, P.dim, NVG_ALIGN_LEFT);
	text(vg, 27.4f, 98.6f, "SURPRISE", 1.8f, P.dim, NVG_ALIGN_RIGHT);
	text(vg, 52.3f, 74.2f, "SUGGEST WHAT", 1.8f, P.dim);
	// the jacks' names
	float J = (PW - 8) / 5;
	const char* JN[5] = {"LEARN", "LIKE", "SKIP", "SUGG", "TASTE"};
	for (int i = 0; i < 5; i++)
		text(vg, 4 + J * (i + 0.5f), 114.2f, JN[i], 2.f, P.ink);
	rect(vg, 3, 116.4f, PW - 6, 10.f, P.plate, 1.f);
	text(vg, PW / 2, 120.6f, "MIDI-MAP · PUSH 2 PAGE HIRN", 1.8f, P.platet, NVG_ALIGN_CENTER, 0.2f);
	text(vg, PW / 2, 124.4f, "← SITS RIGHT OF GENRA CHOP", 1.8f, P.platet, NVG_ALIGN_CENTER, 0.2f);
}

} // namespace hirn

Model* modelHirn = createModel<hirn::Hirn, hirn::HirnWidget>("Hirn");

void init(Plugin* p) {
	pluginInstance = p;
	p->addModel(modelHirn);
}
