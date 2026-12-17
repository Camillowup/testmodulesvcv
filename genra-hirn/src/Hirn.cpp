// SPDX-License-Identifier: GPL-3.0-only
// HIRN (17 Dec 2026): a small AI next to GENRA CHOP that learns from your decisions only (the style you keep, the BPM,
// the sample folder, LOCK and NEW ALL, LIKE and SKIP) and suggests the next one. No sound analysis, no MIDI files fed
// in beforehand. What it learned is a small file in Rack's user folder (GenraHirn/brain.json), the same for every
// patch; FORGET (hold) clears it. Draft 1 (Project-2501 entwuerfe/hirn/hirn_entwurf1.png), 14 HP, light and dark.
// A test plugin of its own (GENRA Test): it reaches GENRA CHOP from outside - its parameters (BPM, the ERA and STYLE
// fields for MIDI-MAP, NEW ALL, LOCK) and its saved state (style, sample). The sample folder is learned and shown;
// loading one from here is not possible from outside GENRA CHOP.
#include <rack.hpp>
#include "Styles.hpp"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <map>
#include <string>
#include <vector>

using namespace rack;

Plugin* pluginInstance;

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

// ---------------------------------------------------------------- what HIRN knows
struct Brain {
	int moves = 0;
	float styleW[NUM_STYLES] = {};
	float bpmSum[NUM_STYLES] = {}, bpmN[NUM_STYLES] = {};
	double allSum = 0, allSq = 0, allN = 0; // every BPM kept
	std::map<std::string, float> folders;
	bool dirty = false;

	static std::string path() { return asset::user("GenraHirn/brain.json"); }
	void clear() { *this = Brain(), dirty = true; }
	void save() {
		json_t* r = json_object();
		json_object_set_new(r, "version", json_integer(1)); // later formats read this one and carry it over
		json_object_set_new(r, "moves", json_integer(moves));
		json_t* st = json_object();
		for (int i = 0; i < NUM_STYLES; i++)
			if (styleW[i] != 0.f || bpmN[i] > 0.f) {
				json_t* o = json_object();
				json_object_set_new(o, "w", json_real(styleW[i]));
				json_object_set_new(o, "bpmSum", json_real(bpmSum[i]));
				json_object_set_new(o, "bpmN", json_real(bpmN[i]));
				json_object_set_new(st, STYLES[i].name, o); // by name: style numbers may move one day
			}
		json_object_set_new(r, "styles", st);
		json_object_set_new(r, "allSum", json_real(allSum));
		json_object_set_new(r, "allSq", json_real(allSq));
		json_object_set_new(r, "allN", json_real(allN));
		json_t* fo = json_object();
		for (auto& f : folders)
			json_object_set_new(fo, f.first.c_str(), json_real(f.second));
		json_object_set_new(r, "folders", fo);
		system::createDirectories(system::getDirectory(path()));
		json_dump_file(r, path().c_str(), JSON_INDENT(1));
		json_decref(r);
		dirty = false;
	}
	void load() {
		json_error_t err;
		json_t* r = json_load_file(path().c_str(), 0, &err);
		if (!r)
			return;
		moves = (int) json_integer_value(json_object_get(r, "moves"));
		if (json_t* st = json_object_get(r, "styles")) {
			const char* k;
			json_t* o;
			json_object_foreach(st, k, o) {
				for (int i = 0; i < NUM_STYLES; i++)
					if (std::string(STYLES[i].name) == k) {
						styleW[i] = (float) json_number_value(json_object_get(o, "w"));
						bpmSum[i] = (float) json_number_value(json_object_get(o, "bpmSum"));
						bpmN[i] = (float) json_number_value(json_object_get(o, "bpmN"));
					}
			}
		}
		allSum = json_number_value(json_object_get(r, "allSum"));
		allSq = json_number_value(json_object_get(r, "allSq"));
		allN = json_number_value(json_object_get(r, "allN"));
		if (json_t* fo = json_object_get(r, "folders")) {
			const char* k;
			json_t* v;
			json_object_foreach(fo, k, v) folders[k] = (float) json_number_value(v);
		}
		json_decref(r);
	}
	/** Something kept: the style, its tempo, the folder (weight w). */
	void learn(int style, float bpm, const std::string& folder, float w) {
		if (style < 0 || style >= NUM_STYLES)
			return;
		styleW[style] += w;
		if (bpm > 20.f) {
			bpmSum[style] += bpm * w, bpmN[style] += w;
			allSum += bpm * w, allSq += bpm * bpm * w, allN += w;
		}
		if (!folder.empty())
			folders[folder] += w;
		moves++;
		dirty = true;
	}
	void judge(int style, const std::string& folder, float w) { // LIKE (+), SKIP / NEW ALL (-)
		if (style >= 0 && style < NUM_STYLES)
			styleW[style] = std::max(-2.f, styleW[style] + w);
		if (!folder.empty())
			folders[folder] = std::max(-2.f, folders[folder] + w * 0.6f);
		moves++;
		dirty = true;
	}
	float bpmOf(int s) const { return bpmN[s] > 0.5f ? bpmSum[s] / bpmN[s] : STYLES[s].bpm; }
};

struct Pick {
	int style = -1;
	float bpm = 0.f;
	std::string folder;
};

// ---------------------------------------------------------------- the module
struct Hirn : Module {
	enum ParamId {
		LEARN_PARAM, LIKE_PARAM, SKIP_PARAM, FORGET_PARAM, TASTE_PARAM,
		WSTYLE_PARAM, WBPM_PARAM, WFOLDER_PARAM, WPATT_PARAM, UNDO_PARAM, SUGG_PARAM,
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
		configSwitch(LEARN_PARAM, 0.f, 1.f, 1.f, "LEARN: HIRN watches your decisions in GENRA CHOP", {"Off", "On"});
		configButton(LIKE_PARAM, "LIKE: this one is good");
		configButton(SKIP_PARAM, "SKIP: not this - and the next suggestion");
		configButton(FORGET_PARAM, "FORGET (hold 2 s): everything learned goes");
		configParam(TASTE_PARAM, 0.f, 1.f, 0.35f, "TASTE (left: as you mostly do it, right: more surprise)", " %", 0.f, 100.f);
		configSwitch(WSTYLE_PARAM, 0.f, 1.f, 1.f, "Suggest the STYLE", {"Off", "On"});
		configSwitch(WBPM_PARAM, 0.f, 1.f, 1.f, "Suggest the BPM", {"Off", "On"});
		configSwitch(WFOLDER_PARAM, 0.f, 1.f, 1.f, "Suggest a sample FOLDER (shown; load it in GENRA CHOP)", {"Off", "On"});
		configSwitch(WPATT_PARAM, 0.f, 1.f, 0.f, "PATT: a new pattern with it (NEW ALL)", {"Off", "On"});
		configButton(UNDO_PARAM, "UNDO: back to before the suggestion");
		configButton(SUGG_PARAM, "SUGGEST: GENRA CHOP takes the next suggestion");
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

struct HirnWidget : ModuleWidget {
	Hirn* hm = nullptr;
	Brain brain;
	Pick next;               // what SUGGEST gives (shown as NEXT)
	bool nextValid = false;
	// GENRA CHOP
	int64_t chopId = -1;
	int curStyle = -1;
	float curBpm = 0.f;
	std::string curFolder;
	double stateSince = 0, lastPoll = -10, lastFind = -10, lastSave = 0, lastHabit = 0;
	int stStyle = -1;
	float stBpm = 0.f;
	std::string stFolder;
	bool prevLock = false, prevNew = false, prevLike = false, prevSkip = false, prevSugg = false, prevUndo = false;
	double forgetFrom = -1;
	std::string note;
	double noteAt = -10;
	// a suggestion in steps (GENRA CHOP's fields take a moment): ERA, then STYLE, then BPM, then NEW ALL
	struct Job {
		int step = -1;
		double at = 0;
		Pick p;
	} job;
	struct Undo {
		bool ok = false;
		int style = -1;
		float bpm = 0;
	} undo;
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
		addParam(createParamCentered<RoundHugeBlackKnob>(mm2px(Vec(17.f, 83.f)), module, Hirn::TASTE_PARAM));
		float gx = 38.f;
		const int W[4] = {Hirn::WSTYLE_PARAM, Hirn::WBPM_PARAM, Hirn::WFOLDER_PARAM, Hirn::WPATT_PARAM};
		const char* WN[4] = {"STYLE", "BPM", "FOLDER", "PATT"};
		for (int i = 0; i < 4; i++)
			btn(gx + 7.f + (i % 2) * 14.6f, 79.f + (i / 2) * 7.6f, 13.6f, 6.2f, W[i], WN[i], true);
		btn(gx + 7.f, 95.4f, 13.6f, 6.2f, Hirn::UNDO_PARAM, "UNDO", false);
		btn(gx + 21.6f, 95.4f, 13.6f, 6.2f, Hirn::SUGG_PARAM, "SUGGEST", false, true);
		float J = (PW - 8) / 5;
		const int IN[5] = {Hirn::LEARN_INPUT, Hirn::LIKE_INPUT, Hirn::SKIP_INPUT, Hirn::SUGG_INPUT, Hirn::TASTE_INPUT};
		for (int i = 0; i < 5; i++)
			addInput(createInputCentered<PJ301MPort>(mm2px(Vec(4 + J * (i + 0.5f), 108.f)), module, IN[i]));
		if (module) {
			brain.load();
			lastSave = system::getTime();
		}
	}
	~HirnWidget() {
		if (hm && brain.dirty)
			brain.save();
	}

	// ---- GENRA CHOP
	Module* chop() {
		Module* m = chopId >= 0 ? APP->engine->getModule(chopId) : nullptr;
		if (m)
			return m;
		chopId = -1;
		double now = system::getTime();
		if (now - lastFind < 1.0)
			return nullptr;
		lastFind = now;
		for (int64_t id : APP->engine->getModuleIds()) {
			Module* x = APP->engine->getModule(id);
			if (x && x->model && x->model->plugin && x->model->plugin->slug == "GenraChop" && x->model->slug == "GenraChop") {
				chopId = id;
				return x;
			}
		}
		return nullptr;
	}
	/** GENRA CHOP's style and sample (its saved state), its BPM. */
	bool read(Module* c) {
		json_t* j = c->dataToJson();
		if (!j)
			return false;
		curStyle = (int) json_integer_value(json_object_get(j, "style"));
		const char* s = json_string_value(json_object_get(j, "sample"));
		std::string path = s ? s : "";
		curFolder = path.empty() ? "" : system::getFilename(system::getDirectory(path));
		json_decref(j);
		curBpm = c->params.size() > (size_t) C_BPM ? c->params[C_BPM].getValue() : 0.f;
		return true;
	}
	void say(const std::string& s) { note = s, noteAt = system::getTime(); }

	// ---- the suggestion
	Pick think(bool forReal) {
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
		// the folder: those liked, by weight (TASTE: more often one seldom used)
		float fs = 0.f;
		std::vector<std::pair<std::string, float>> f;
		for (auto& x : brain.folders)
			if (x.second > 0.f) {
				f.push_back({x.first, std::pow(x.second + 0.1f, 1.f / T)});
				fs += f.back().second;
			}
		if (fs > 0.f) {
			float q = random::uniform() * fs;
			for (auto& x : f) {
				q -= x.second;
				if (q <= 0.f) {
					p.folder = x.first;
					break;
				}
			}
		}
		(void) forReal;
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
		Module* c = chop();
		if (!c)
			return;
		undo.ok = true, undo.style = curStyle, undo.bpm = curBpm;
		job.p = p;
		job.step = 0;
		job.at = system::getTime();
	}
	void jobStep() {
		if (job.step < 0)
			return;
		double now = system::getTime();
		if (now < job.at)
			return;
		Module* c = chop();
		if (!c) {
			job.step = -1;
			return;
		}
		const Pick& p = job.p;
		bool sty = hm->params[Hirn::WSTYLE_PARAM].getValue() > 0.5f && p.style >= 0;
		bool bpm = hm->params[Hirn::WBPM_PARAM].getValue() > 0.5f && p.bpm > 20.f;
		bool patt = hm->params[Hirn::WPATT_PARAM].getValue() > 0.5f;
		switch (job.step) {
			case 0: // ERA
				if (sty && (curStyle < 0 || STYLES[curStyle].era != STYLES[p.style].era))
					param(c, C_ERA, nudge((float) STYLES[p.style].era / (NUM_ERAS - 1)));
				job.step = 1, job.at = now + (sty ? 0.5 : 0.0);
				break;
			case 1: { // STYLE in the era
				if (sty) {
					int idx, n;
					inEra(p.style, idx, n);
					if (n > 1)
						param(c, C_STYLE, nudge((float) idx / (n - 1)));
				}
				job.step = 2, job.at = now + (sty ? 0.5 : 0.0);
				break;
			}
			case 2: // BPM (after the style: it sets its own)
				if (bpm)
					param(c, C_BPM, p.bpm);
				job.step = 3, job.at = now + 0.1;
				break;
			case 3:
				if (patt) {
					param(c, C_NEWALL, 1.f);
					releaseNewAt = now + 0.06;
				}
				job.step = -1;
				std::string s = "NOW " + std::string(sty ? STYLES[p.style].shortName : "") + (bpm ? string::f(" · %.0f BPM", p.bpm) : "");
				if (hm->params[Hirn::WFOLDER_PARAM].getValue() > 0.5f && !p.folder.empty())
					s += " · LOAD " + p.folder;
				say(s);
				break;
		}
	}
	void doUndo() {
		if (!undo.ok)
			return;
		Pick p;
		p.style = undo.style, p.bpm = undo.bpm;
		undo.ok = false;
		job.p = p, job.step = 0, job.at = system::getTime();
		say("UNDO");
	}

	void step() override {
		ModuleWidget::step();
		if (!hm)
			return;
		double now = system::getTime();
		Module* c = chop();
		bool learn = hm->params[Hirn::LEARN_PARAM].getValue() > 0.5f;
		// the jacks
		if (hm->req[0].exchange(0) % 2)
			hm->params[Hirn::LEARN_PARAM].setValue(learn ? 0.f : 1.f);
		int likeJ = hm->req[1].exchange(0), skipJ = hm->req[2].exchange(0), suggJ = hm->req[3].exchange(0);
		// GENRA CHOP's state: once a second
		if (c && now - lastPoll > 1.0) {
			lastPoll = now;
			read(c);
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
		// LOCK = good, NEW ALL = not quite (GENRA CHOP's buttons)
		if (c && c->params.size() > (size_t) C_NEWALL) {
			bool lk = c->params[C_LOCK].getValue() > 0.5f, nw = c->params[C_NEWALL].getValue() > 0.5f;
			if (learn && lk && !prevLock)
				brain.judge(curStyle, curFolder, 0.7f), nextValid = false;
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
			brain.judge(curStyle, curFolder, 3.f);
			nextValid = false;
			say("LIKE · " + std::string(curStyle >= 0 ? STYLES[curStyle].shortName : ""));
		}
		bool skip = edge(Hirn::SKIP_PARAM, prevSkip) || skipJ;
		if (skip) {
			brain.judge(curStyle, curFolder, -1.5f);
			nextValid = false;
		}
		if (!nextValid) {
			next = think(false);
			nextValid = true;
		}
		if (edge(Hirn::SUGG_PARAM, prevSugg) || suggJ || skip) {
			if (c) {
				apply(next);
				next = think(true);
			} else
				say("NO GENRA CHOP IN THE RACK");
		}
		if (edge(Hirn::UNDO_PARAM, prevUndo))
			doUndo();
		jobStep();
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
		menu->addChild(createMenuLabel("What HIRN learned: " + Brain::path()));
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
	rect(vg, 27.2f, 3.4f, 1.2f, 7.f, P.red, 0.2f);
	text(vg, 29.8f, 6.f, "GENRA CHOP", 1.8f, P.dim, NVG_ALIGN_LEFT, 0.35f);
	text(vg, 29.8f, 9.5f, "AI ASSIST", 1.8f, P.dim, NVG_ALIGN_LEFT, 0.35f);
	// the display
	rect(vg, 3, 13.f, PW - 6, 33.f, P.graph, 1.f);
	rect(vg, 4.2f, 14.2f, PW - 8.4f, 30.6f, P.lcd, 0.6f);
	NVGcolor L = P.lcdink;
	if (!w || !m) {
		text(vg, 6, 18.f, "LEARNED  1 284 MOVES", 1.9f, L, NVG_ALIGN_LEFT, 0.12f);
		text(vg, 6, 41.6f, "NEXT ▶ LO-FI · 88 BPM · Dusty Keys", 1.9f, L, NVG_ALIGN_LEFT, 0.1f);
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
				text(vg, 6, y + 1.5f, w->chopId >= 0 ? "PLAY - HIRN WATCHES" : "NO GENRA CHOP IN THE RACK", 1.8f, L, NVG_ALIGN_LEFT, 0.1f);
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
			l3 += (l3.empty() ? "" : "   ") + std::string("FOLDER ") + (fav.size() > 14 ? fav.substr(0, 14) : fav);
		text(vg, 6, 37.4f, l3, 1.8f, L, NVG_ALIGN_LEFT, 0.1f);
		std::string l4;
		if (system::getTime() - w->noteAt < 4.0)
			l4 = w->note;
		else if (w->nextValid && w->next.style >= 0) {
			l4 = "NEXT ▶ " + string::uppercase(STYLES[w->next.style].shortName) + string::f(" · %.0f BPM", w->next.bpm);
			if (!w->next.folder.empty())
				l4 += " · " + w->next.folder;
		}
		if (l4.size() > 40)
			l4 = l4.substr(0, 40);
		text(vg, 6, 41.6f, l4, 1.9f, L, NVG_ALIGN_LEFT, 0.1f);
	}
	// the sections
	auto section = [&](float y, float h, const char* name) {
		rect(vg, 3, y, PW - 6, h, P.sec, 1.f);
		rect(vg, 3, y, PW - 6, 5.f, P.graph, 1.f);
		rect(vg, 3, y + 2.8f, PW - 6, 2.2f, P.graph);
		text(vg, PW / 2, y + 3.6f, name, 1.8f, P.cream, NVG_ALIGN_CENTER, 0.35f);
	};
	section(48.f, 17.f, "LEARN");
	text(vg, 3 + (PW - 6) * 3.5f / 4, 63.6f, "HOLD", 1.8f, P.dim);
	section(67.f, 34.f, "SUGGEST");
	// the knob's ring
	nvgBeginPath(vg);
	nvgCircle(vg, mm2px(17.f), mm2px(83.f), mm2px(8.6f));
	nvgStrokeColor(vg, P.acc);
	nvgStrokeWidth(vg, mm2px(0.6f));
	nvgStroke(vg);
	text(vg, 17.f, 95.6f, "TASTE", 2.f, P.ink);
	text(vg, 7.8f, 98.6f, "HABIT", 1.8f, P.dim, NVG_ALIGN_LEFT);
	text(vg, 26.2f, 98.6f, "SURPRISE", 1.8f, P.dim, NVG_ALIGN_RIGHT);
	text(vg, 52.f, 74.8f, "SUGGEST WHAT", 1.8f, P.dim);
	// the jacks' names
	float J = (PW - 8) / 5;
	const char* JN[5] = {"LEARN", "LIKE", "SKIP", "SUGG", "TASTE"};
	for (int i = 0; i < 5; i++)
		text(vg, 4 + J * (i + 0.5f), 113.4f, JN[i], 2.f, P.ink);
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
