// SPDX-License-Identifier: GPL-3.0-only
// BEBEN – the bass synth of GENRA Test (8 Dec 2026): SUB, BODY and TOP layers, filter with its own envelope, LFO with
// three targets (free or in time, 1 bar to 1/64, dotted and triplets), four FX slots in a row, FX MACRO, MONO / LEGATO /
// POLY (4 voices). Follows GENRA CHOP and GENRA TECHNO without cables (right-click › Follow). Sound: BebenEngine.hpp.
// Panel: tools/beben_panel.py. Approved sketch: Project-2501/entwuerfe/beben/.
#include "../plugin.hpp"
#include "../../genra/Follow.hpp"
#include "../../genra/OutLimit.hpp"
#include "../../genra/ui/GenraUI.hpp"
#include "../../genra/ui/PresetBank.hpp"
#include "BebenEngine.hpp"
#include "BebenPresets.hpp"
#include "BebenLayout.hpp"
#include <atomic>
#include <map>
#include <mutex>
#include <osdialog.h>

namespace beben {

namespace L = blayout;
namespace gui = genra_ui;

static const NVGcolor GREEN = nvgRGB(0xb8, 0xf2, 0x3a);
static const NVGcolor FXGREEN = nvgRGB(0x7f, 0xb3, 0x3a);
static const NVGcolor FXDARK = nvgRGB(0x5f, 0x8f, 0x2a);
static const NVGcolor SUBC = nvgRGB(0x7f, 0xd0, 0xff), TOPC = nvgRGB(0xff, 0x8a, 0x2a);
static const NVGcolor SCREEN = nvgRGB(0x07, 0x08, 0x0a);

// ------------------------------------------------------------------------------------------------ the wavetable folder
static std::string& wtDir() {
	static std::string d;
	return d;
}
static std::string settingsPath() { return asset::user("Genra/beben.json"); }
static void loadSettings() {
	static bool done = false;
	if (done)
		return;
	done = true;
	json_t* j = json_load_file(settingsPath().c_str(), 0, nullptr);
	if (!j)
		return;
	if (json_t* d = json_object_get(j, "wavetableFolder"))
		wtDir() = json_string_value(d) ? json_string_value(d) : "";
	json_decref(j);
}
static void saveSettings() {
	system::createDirectories(asset::user("Genra"));
	json_t* j = json_object();
	json_object_set_new(j, "wavetableFolder", json_string(wtDir().c_str()));
	json_dump_file(j, settingsPath().c_str(), JSON_INDENT(2));
	json_decref(j);
}
/** The WAV files in the folder and its sub folders (one level), sorted. */
static std::vector<std::string> wtFiles() {
	std::vector<std::string> v;
	std::string d = wtDir();
	if (d.empty())
		return v;
	std::function<void(const std::string&, int)> scan = [&](const std::string& dir, int depth) {
		std::vector<std::string> es;
		try {
			es = system::getEntries(dir);
		} catch (std::exception& e) {
			return;
		}
		std::sort(es.begin(), es.end());
		for (const std::string& e : es) {
			bool isDir = false;
			try {
				isDir = system::isDirectory(e);
			} catch (std::exception& ex) {
			}
			if (isDir && depth < 1)
				scan(e, depth + 1);
			else if (string::lowercase(system::getExtension(e)) == ".wav")
				v.push_back(e);
		}
	};
	scan(d, 0);
	if (v.size() > 512)
		v.resize(512);
	return v;
}

// ------------------------------------------------------------------------------------------------ the module
struct Beben : Module, follow::Host {
	enum InputId {
		VOCT_INPUT, GATE_INPUT, VEL_INPUT, ACC_INPUT, SLIDE_INPUT, CLOCK_INPUT, RESET_INPUT,
		CVSUB_INPUT, CVBODY_INPUT, CVTOP_INPUT, CVTONE_INPUT, CVCUT_INPUT, CVRES_INPUT,
		CVFX1_INPUT, CVFX2_INPUT, CVFX3_INPUT, CVFX4_INPUT, EXTL_INPUT, EXTR_INPUT, NUM_INPUTS
	};
	enum OutputId { ENV_OUTPUT, SUB_OUTPUT, L_OUTPUT, R_OUTPUT, NUM_OUTPUTS };
	static const int PRESETSEL_PARAM = NUM_PARAMS;

	Engine eng;
	genra_presets::Bank bank;
	float pv[NUM_PARAMS];
	dsp::SchmittTrigger clockTrig, resetTrig;
	bool gateHi[NVOICES] = {};
	long ticks = 0;
	float sinceClk = 1e9f, clkPeriod = 0.f;
	// the wavetables: built-in, then the folder's; what is loaded stays until the module goes
	std::atomic<const Table*> wt{nullptr};
	std::map<std::string, std::shared_ptr<Table>> wtCache;
	std::vector<std::string> wtList; // the folder's files (UI thread)
	int wtShown = -1;
	std::string wtName;

	Beben() {
		config(NUM_PARAMS + 1, NUM_INPUTS, NUM_OUTPUTS, 0);
		loadSettings();
		float d[NUM_PARAMS];
		defaults(d);
		auto names = [](const char* const* n, int c) { return std::vector<std::string>(n, n + c); };
		configSwitch(SUB_MODEL, 0.f, NUM_SUB - 1, d[SUB_MODEL], "SUB model", names(SUB_NAMES, NUM_SUB));
		configSwitch(BODY_MODEL, 0.f, NUM_BODY - 1, d[BODY_MODEL], "BODY model", names(BODY_NAMES, NUM_BODY));
		configSwitch(TOP_MODEL, 0.f, NUM_TOP - 1, d[TOP_MODEL], "TOP model", names(TOP_NAMES, NUM_TOP));
		const char* lay[3] = {"SUB", "BODY", "TOP"};
		int lv[3] = {SUB_LEVEL, BODY_LEVEL, TOP_LEVEL}, tn[3] = {SUB_TONE, BODY_TONE, TOP_TONE}, oc[3] = {SUB_OCT, BODY_OCT, TOP_OCT};
		for (int i = 0; i < 3; i++) {
			configParam(lv[i], 0.f, 1.f, d[lv[i]], std::string(lay[i]) + " level", " %", 0.f, 100.f);
			configParam(tn[i], 0.f, 1.f, d[tn[i]], std::string(lay[i]) + " tone (low-pass; fully right: open)", " %", 0.f, 100.f);
			configParam(oc[i], -2.f, 2.f, d[oc[i]], std::string(lay[i]) + " octave");
			paramQuantities[oc[i]]->snapEnabled = true;
		}
		configParam<ModelQuantity>(SUB_SHAPE, 0.f, 1.f, d[SUB_SHAPE], "SUB shape", " %", 0.f, 100.f);
		configParam(SUB_DRIVE, 0.f, 1.f, d[SUB_DRIVE], "SUB drive", " %", 0.f, 100.f);
		configParam<ModelQuantity>(SUB_PENV, 0.f, 1.f, d[SUB_PENV], "SUB pitch envelope (the drop at the start)", " %", 0.f, 100.f);
		configParam<ModelQuantity>(BODY_DETUNE, 0.f, 1.f, d[BODY_DETUNE], "BODY detune", " %", 0.f, 100.f);
		configParam<ModelQuantity>(BODY_CHAR, 0.f, 1.f, d[BODY_CHAR], "BODY character", " %", 0.f, 100.f);
		configParam(BODY_FSEND, 0.f, 1.f, d[BODY_FSEND], "BODY through the filter (the rest goes past it)", " %", 0.f, 100.f);
		configParam<ModelQuantity>(TOP_GROWL, 0.f, 1.f, d[TOP_GROWL], "TOP growl", " %", 0.f, 100.f);
		configParam<ModelQuantity>(TOP_MOTION, 0.f, 1.f, d[TOP_MOTION], "TOP motion", " %", 0.f, 100.f);
		configParam(TOP_FSEND, 0.f, 1.f, d[TOP_FSEND], "TOP through the filter (the rest goes past it)", " %", 0.f, 100.f);
		std::vector<std::string> fn(gmono::FILTER_NAMES, gmono::FILTER_NAMES + gmono::NUM_FILTERS);
		configSwitch(FTYPE, 0.f, gmono::NUM_FILTERS - 1, d[FTYPE], "Filter type", fn);
		configParam(CUTOFF, 0.f, 1.f, d[CUTOFF], "Cutoff", " Hz", 1000.f, 20.f);
		configParam(RES, 0.f, 1.f, d[RES], "Resonance", " %", 0.f, 100.f);
		configParam(FENV, -1.f, 1.f, d[FENV], "Filter envelope amount", " %", 0.f, 100.f);
		configParam(FDRIVE, 0.f, 1.f, d[FDRIVE], "Filter drive", " %", 0.f, 100.f);
		configParam(KEY, 0.f, 1.f, d[KEY], "Key tracking", " %", 0.f, 100.f);
		const char* st[4] = {"attack", "decay", "sustain", "release"};
		for (int i = 0; i < 4; i++) {
			if (i == 2) {
				configParam(AS, 0.f, 1.f, d[AS], "Amp sustain", " %", 0.f, 100.f);
				configParam(FS, 0.f, 1.f, d[FS], "Filter envelope sustain", " %", 0.f, 100.f);
			} else {
				configParam<TimeQuantity>(AA + i, 0.f, 1.f, d[AA + i], std::string("Amp ") + st[i]);
				configParam<TimeQuantity>(FA + i, 0.f, 1.f, d[FA + i], std::string("Filter envelope ") + st[i]);
			}
		}
		configParam(GLIDE, 0.f, 1.f, d[GLIDE], "Glide", " s", 0.f, 1.f);
		configParam(FVEL, 0.f, 1.f, d[FVEL], "Velocity › filter envelope", " %", 0.f, 100.f);
		configParam<RateQuantity>(LFO_RATE, 0.f, 1.f, d[LFO_RATE], "LFO rate");
		configParam<ShapeQuantity>(LFO_SHAPE, 0.f, 1.f, d[LFO_SHAPE], "LFO shape");
		configSwitch(LFO_SYNC, 0.f, 1.f, d[LFO_SYNC], "LFO sync to the clock", {"Free (Hz)", "In time (1 bar … 1/64, dotted, triplets)"});
		std::vector<std::string> tg(TARGET_NAMES, TARGET_NAMES + NUM_TARGETS);
		for (int i = 0; i < 3; i++) {
			configSwitch(LFO_DEST + i, 0.f, NUM_TARGETS - 1, d[LFO_DEST + i], string::f("LFO target %d", i + 1), tg);
			configParam(LFO_AMT + i, -1.f, 1.f, d[LFO_AMT + i], string::f("LFO amount %d", i + 1), " %", 0.f, 100.f);
		}
		configSwitch(VMODE, 0.f, 2.f, d[VMODE], "Voices", {"MONO", "LEGATO", "POLY (4 voices)"});
		std::vector<std::string> ef(EFFECT_NAMES, EFFECT_NAMES + NUM_EFFECTS);
		for (int s = 0; s < 4; s++) {
			configSwitch(FX_ON + s, 0.f, 1.f, d[FX_ON + s], string::f("FX %d on", s + 1), {"Off", "On"});
			configSwitch(FX_EFFECT + s, 0.f, NUM_EFFECTS - 1, d[FX_EFFECT + s], string::f("FX %d effect", s + 1), ef);
			configParam<TypeQuantity>(FX_TYPE + s, 0.f, MAX_TYPES - 1, d[FX_TYPE + s], string::f("FX %d type", s + 1));
			paramQuantities[FX_TYPE + s]->snapEnabled = true;
			for (int k = 0; k < 4; k++)
				configParam<FxKnobQuantity>(FX_K + s * 4 + k, 0.f, 1.f, d[FX_K + s * 4 + k], "", " %", 0.f, 100.f);
			configParam(MACRO_FX + s, 0.f, 1.f, d[MACRO_FX + s], string::f("FX %d amount", s + 1), " %", 0.f, 100.f);
		}
		configParam(MACRO_SUBFX, 0.f, 1.f, d[MACRO_SUBFX], "SUB › FX (how much of the SUB goes through the effects)", " %", 0.f, 100.f);
		configParam(MACRO_WET, 0.f, 1.f, d[MACRO_WET], "DRY / WET of the effects", " %", 0.f, 100.f);
		for (int i = 0; i < NUM_PARAMS; i++)
			paramQuantities[i]->randomizeEnabled = false;
		configInput(VOCT_INPUT, "V/Oct (polyphonic: POLY plays up to 4)");
		configInput(GATE_INPUT, "Gate (polyphonic)");
		configInput(VEL_INPUT, "Velocity (0..10 V, polyphonic)");
		configInput(ACC_INPUT, "Accent (high: louder, the filter opens)");
		configInput(SLIDE_INPUT, "Slide (high: glide, and in LEGATO a tie)");
		configInput(CLOCK_INPUT, "Clock (16ths: the LFO in time, WOBBLE)");
		configInput(RESET_INPUT, "Reset");
		const char* cvn[6] = {"SUB level", "BODY level", "TOP level", "TONE of all layers", "Cutoff (1 V/oct)", "Resonance"};
		for (int i = 0; i < 6; i++)
			configInput(CVSUB_INPUT + i, std::string("CV ") + cvn[i]);
		for (int s = 0; s < 4; s++)
			configInput(CVFX1_INPUT + s, string::f("CV FX %d amount", s + 1));
		configInput(EXTL_INPUT, "External in L (through the effects)");
		configInput(EXTR_INPUT, "External in R");
		configOutput(ENV_OUTPUT, "Amp envelope (0..10 V)");
		configOutput(SUB_OUTPUT, "SUB alone (patched: the SUB leaves L/R)");
		configOutput(L_OUTPUT, "Left");
		configOutput(R_OUTPUT, "Right");

		srcName = "BEBEN";
		audioL = L_OUTPUT;
		audioR = R_OUTPUT;
		fol.bind(VOCT_INPUT, follow::VOCT);
		fol.bind(GATE_INPUT, follow::GATE);
		fol.bind(VEL_INPUT, follow::VEL);
		fol.bind(ACC_INPUT, follow::ACC);
		fol.bind(SLIDE_INPUT, follow::SLIDE);
		fol.bind(CLOCK_INPUT, follow::CLOCK);
		fol.bind(RESET_INPUT, follow::RESET);
		fol.track = follow::T_BASS; // a new BEBEN plays the bass track right away (a cable always wins)

		genra_presel::config(this, PRESETSEL_PARAM);
		genra_presets::Factory f;
		f.count = (int) factory().size();
		f.style = [](int i) { return factory()[i].kind.c_str(); };
		f.name = [](int i) { return factory()[i].name.c_str(); };
		f.info = [](int i) {
			const float* v = factory()[i].v.data();
			static std::string s;
			s = std::string(SUB_NAMES[(int) v[SUB_MODEL]]) + " · " + BODY_NAMES[(int) v[BODY_MODEL]];
			return s.c_str();
		};
		f.values = [](int i, float* v) {
			for (int k = 0; k < NUM_PARAMS; k++)
				v[k] = factory()[i].v[k];
		};
		f.gain = [](int i) { return factory()[i].gain; };
		bank.sel = PRESETSEL_PARAM;
		bank.init(this, f, asset::user("Genra/BebenPresets"));
		wt = builtins()[0].get();
		wtList = wtFiles();
	}

	// ---- tooltips that change with the model / effect
	struct ModelQuantity : ParamQuantity {
		std::string getDescription() override {
			Beben* m = dynamic_cast<Beben*>(module);
			if (!m)
				return "";
			auto I = [&](int id, int n) { return clamp((int) std::round(m->params[id].getValue()), 0, n - 1); };
			if (paramId == SUB_SHAPE || paramId == SUB_PENV)
				return SUB_HELP[I(SUB_MODEL, NUM_SUB)];
			if (paramId == BODY_DETUNE || paramId == BODY_CHAR)
				return BODY_HELP[I(BODY_MODEL, NUM_BODY)];
			return TOP_HELP[I(TOP_MODEL, NUM_TOP)];
		}
	};
	struct TimeQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			float t = knobTime(getValue());
			return t < 1.f ? string::f("%.0f ms", t * 1000.f) : string::f("%.2f s", t);
		}
		std::string getUnit() override { return ""; }
	};
	struct RateQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			if (module && module->params[LFO_SYNC].getValue() > 0.5f)
				return RATE_NAMES[rateIndex(getValue())];
			return string::f("%.2f Hz", freeHz(getValue()));
		}
		std::string getUnit() override { return ""; }
	};
	struct ShapeQuantity : ParamQuantity {
		std::string getDisplayValueString() override { return LSHAPE_NAMES[shapeIndex(getValue())]; }
		std::string getUnit() override { return ""; }
	};
	struct TypeQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			if (!module)
				return "";
			int s = paramId - FX_TYPE;
			int e = clamp((int) std::round(module->params[FX_EFFECT + s].getValue()), 0, NUM_EFFECTS - 1);
			int t = clamp((int) std::round(getValue()), 0, TYPE_COUNT[e] - 1);
			return TYPE_NAMES[e][t];
		}
		std::string getUnit() override { return ""; }
	};
	struct FxKnobQuantity : ParamQuantity {
		std::string getLabel() override {
			if (!module)
				return "FX";
			int s = (paramId - FX_K) / 4, k = (paramId - FX_K) % 4;
			int e = clamp((int) std::round(module->params[FX_EFFECT + s].getValue()), 0, NUM_EFFECTS - 1);
			return string::f("FX %d %s %s", s + 1, EFFECT_NAMES[e], KNOB_NAMES[e][k]);
		}
	};

	void onRemove(const RemoveEvent& e) override { follow::gone(this); }
	void onPortChange(const PortChangeEvent& e) override { fol.portChange(e); }
	void onSampleRateChange(const SampleRateChangeEvent& e) override { eng.setSampleRate(e.sampleRate); }
	void onAdd(const AddEvent& e) override { eng.setSampleRate(APP->engine->getSampleRate()); }
	void onReset(const ResetEvent& e) override {
		Module::onReset(e);
		bank.reset();
	}

	void process(const ProcessArgs& args) override {
		fol.process(this, args.frame);
		for (int i = 0; i < NUM_PARAMS; i++)
			pv[i] = params[i].getValue();
		EngineIn in;
		// notes: in POLY up to 4 channels, else the first
		int ch = std::max(1, std::min(NVOICES, inputs[GATE_INPUT].getChannels()));
		in.channels = ch;
		for (int c = 0; c < NVOICES; c++) {
			float g = inputs[GATE_INPUT].getPolyVoltage(c);
			gateHi[c] = gateHi[c] ? g > 0.5f : g >= 1.f;
			in.gate[c] = c < ch && gateHi[c];
			in.voct[c] = inputs[VOCT_INPUT].getPolyVoltage(c);
			in.vel[c] = inputs[VEL_INPUT].isConnected() ? clamp(inputs[VEL_INPUT].getPolyVoltage(c) / 10.f, 0.f, 1.f) : 0.8f;
		}
		in.acc = inputs[ACC_INPUT].getVoltage() >= 1.f;
		in.slideConnected = inputs[SLIDE_INPUT].isConnected();
		in.slide = inputs[SLIDE_INPUT].getVoltage() >= 1.f;
		for (int i = 0; i < NUM_CV; i++)
			in.cv[i] = inputs[CVSUB_INPUT + i].getVoltage();
		in.extL = inputs[EXTL_INPUT].getVoltage();
		in.extR = inputs[EXTR_INPUT].isConnected() ? inputs[EXTR_INPUT].getVoltage() : in.extL;
		// the clock: 16ths counted, the position between two of them from the last period
		sinceClk += 1.f;
		if (resetTrig.process(inputs[RESET_INPUT].getVoltage(), 0.1f, 1.f))
			ticks = 0, sinceClk = 0.f;
		if (clockTrig.process(inputs[CLOCK_INPUT].getVoltage(), 0.1f, 1.f)) {
			if (sinceClk < args.sampleRate * 2.f && sinceClk > 1.f)
				clkPeriod = sinceClk;
			ticks++;
			sinceClk = 0.f;
		}
		bool clockOn = inputs[CLOCK_INPUT].isConnected() && clkPeriod > 0.f && sinceClk < args.sampleRate * 2.f;
		if (clockOn) {
			in.sixteenths = (double) ticks + std::min(0.999, (double) sinceClk / clkPeriod);
			in.beatSec = 4.f * clkPeriod / args.sampleRate;
		}
		in.subOut = outputs[SUB_OUTPUT].isConnected();
		eng.table = wt.load();
		EngineOut o;
		eng.process(pv, in, o);
		float g = 5.f * bank.gain;
		outputs[L_OUTPUT].setVoltage(genra_out::limit(o.l * g));
		outputs[R_OUTPUT].setVoltage(genra_out::limit(o.r * g));
		outputs[SUB_OUTPUT].setVoltage(genra_out::limit(o.sub * g));
		outputs[ENV_OUTPUT].setVoltage(10.f * o.env);
	}

	// ---- the wavetable for TOP › WAVETABLE (UI thread): MOTION chooses among the built-in and the folder's
	int wtCount() { return (int) builtins().size() + (int) wtList.size(); }
	void wtStep() {
		int n = wtCount();
		int i = clamp((int) std::round(params[TOP_MOTION].getValue() * (n - 1)), 0, n - 1);
		if (i == wtShown)
			return;
		wtShown = i;
		int nb = (int) builtins().size();
		if (i < nb) {
			wt = builtins()[i].get();
			wtName = builtins()[i]->name;
			return;
		}
		const std::string& path = wtList[i - nb];
		auto it = wtCache.find(path);
		std::shared_ptr<Table> t = it != wtCache.end() ? it->second : nullptr;
		if (!t) {
			t = loadWav(path, string::uppercase(system::getStem(path)));
			if (t)
				wtCache[path] = t; // kept until the module goes (the audio thread may still read the old one)
		}
		if (t) {
			wt = t.get();
			wtName = t->name;
		} else
			wtName = "UNREADABLE";
	}
	void rescanTables() {
		wtList = wtFiles();
		wtShown = -1;
	}

	int hostPresetCount() override { return bank.count(); }
	void hostPresetInfo(int i, char* name, int nl, char* style, int sl) override {
		follow::putStr(name, nl, bank.nameOf(i).c_str());
		follow::putStr(style, sl, i >= 0 && i < bank.f.count && bank.f.style ? bank.f.style(i) : "");
	}
	int hostPresetCurrent() override { return bank.preset; }
	void hostPresetLoad(int i) override { bank.load(i); }

	json_t* dataToJson() override {
		json_t* j = json_object();
		bank.toJson(j);
		fol.toJson(j);
		return j;
	}
	void dataFromJson(json_t* j) override {
		bank.selCode++;
		fol.fromJson(j);
		bank.fromJson(j);
	}
};

// ------------------------------------------------------------------------------------------------ widgets
/** A dropdown for a switch parameter: the name (and a short info), a click opens the list, the wheel steps. */
struct ChoiceField : app::ParamWidget {
	std::function<int()> count = []() { return 1; };
	std::function<std::string(int)> name = [](int) { return std::string(); };
	std::function<std::string(int)> info = [](int) { return std::string(); };
	std::function<void(int, history::ComplexAction*)> onSet; // more to change with it (the FX slot's knobs)
	std::string title;
	NVGcolor col = gui::TXT;
	float size = 7.0f;
	int value() {
		engine::ParamQuantity* pq = getParamQuantity();
		return pq ? clamp((int) std::round(pq->getValue()), 0, count() - 1) : 0;
	}
	void set(int t) {
		if (!module)
			return;
		int old = value();
		if (t == old)
			return;
		history::ComplexAction* ca = new history::ComplexAction;
		ca->name = "change " + title;
		history::ParamChange* h = new history::ParamChange;
		h->moduleId = module->id, h->paramId = paramId, h->oldValue = (float) old, h->newValue = (float) t;
		module->params[paramId].setValue((float) t);
		ca->push(h);
		if (onSet)
			onSet(t, ca);
		APP->history->push(ca);
	}
	void onButton(const ButtonEvent& e) override {
		if (e.action == GLFW_PRESS && e.button == GLFW_MOUSE_BUTTON_LEFT && module) {
			ParamWidget::onButton(e); // (MIDI-MAP learns it)
			Menu* menu = createMenu();
			menu->addChild(createMenuLabel(title));
			for (int i = 0; i < count(); i++)
				menu->addChild(createCheckMenuItem(name(i), info(i), [=]() { return value() == i; }, [=]() { set(i); }));
			e.consume(this);
			return;
		}
		ParamWidget::onButton(e);
	}
	void onHoverScroll(const HoverScrollEvent& e) override {
		if (module && e.scrollDelta.y != 0.f) {
			set(clamp(value() + (e.scrollDelta.y < 0.f ? 1 : -1), 0, count() - 1));
			e.consume(this);
			return;
		}
		ParamWidget::onHoverScroll(e);
	}
	void draw(const DrawArgs& args) override {}
	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer == 1) {
			int t = module ? value() : 0;
			auto f = gui::boldFont();
			nvgSave(args.vg);
			nvgScissor(args.vg, 0, 0, box.size.x - mm2px(3.f), box.size.y);
			gui::text(args.vg, f, mm2px(1.3f), box.size.y / 2 + size * 0.36f, name(t), size, col, NVG_ALIGN_LEFT, 0.6f);
			nvgRestore(args.vg);
		}
		ParamWidget::drawLayer(args, layer);
	}
};

/** A key that holds its state (FX on, SYNC): lit with a text. */
struct LatchKey : app::ParamWidget {
	std::string label;
	NVGcolor lit = GREEN, txt = nvgRGB(0x10, 0x14, 0x08);
	float size = 6.f;
	void onButton(const ButtonEvent& e) override {
		if (e.action == GLFW_PRESS && e.button == GLFW_MOUSE_BUTTON_LEFT) {
			if (engine::ParamQuantity* pq = getParamQuantity())
				pq->setValue(pq->getValue() > 0.5f ? 0.f : 1.f);
			ParamWidget::onButton(e);
			e.consume(this);
			return;
		}
		ParamWidget::onButton(e);
	}
	void draw(const DrawArgs& args) override {}
	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer == 1) {
			bool on = module && module->params[paramId].getValue() > 0.5f;
			nvgBeginPath(args.vg);
			nvgRoundedRect(args.vg, 0.5f, 0.5f, box.size.x - 1.f, box.size.y - 1.f, 2.f);
			nvgFillColor(args.vg, on ? lit : nvgRGB(0x1a, 0x1c, 0x22));
			nvgFill(args.vg);
			gui::text(args.vg, gui::boldFont(), box.size.x / 2, box.size.y / 2 + size * 0.36f, label, size,
			          on ? txt : gui::DIM, NVG_ALIGN_CENTER, 0.6f);
		}
		ParamWidget::drawLayer(args, layer);
	}
};

/** MONO · LEGATO · POLY 4: three segments, a click picks one. */
struct ModeSwitch : app::ParamWidget {
	void onButton(const ButtonEvent& e) override {
		if (e.action == GLFW_PRESS && e.button == GLFW_MOUSE_BUTTON_LEFT) {
			if (engine::ParamQuantity* pq = getParamQuantity())
				pq->setValue((float) clamp((int) (e.pos.x / (box.size.x / 3.f)), 0, 2));
			ParamWidget::onButton(e);
			e.consume(this);
			return;
		}
		ParamWidget::onButton(e);
	}
	void draw(const DrawArgs& args) override {}
	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer == 1) {
			int v = module ? clamp((int) std::round(module->params[paramId].getValue()), 0, 2) : 1;
			const char* n[3] = {"MONO", "LEGATO", "POLY 4"};
			float sw = box.size.x / 3.f;
			for (int i = 0; i < 3; i++) {
				nvgBeginPath(args.vg);
				nvgRoundedRect(args.vg, i * sw + 0.5f, 0.f, sw - 2.f, box.size.y, 2.f);
				nvgFillColor(args.vg, i == v ? GREEN : nvgRGB(0x1e, 0x20, 0x26));
				nvgFill(args.vg);
				gui::text(args.vg, gui::boldFont(), i * sw + sw / 2 - 0.75f, box.size.y / 2 + 2.f, n[i], 5.6f,
				          i == v ? nvgRGB(0x14, 0x15, 0x19) : gui::DIM, NVG_ALIGN_CENTER, 0.5f);
			}
		}
		ParamWidget::drawLayer(args, layer);
	}
};

/** A small bipolar knob (the LFO amounts), drawn. */
struct MiniKnob : app::Knob {
	MiniKnob() {
		box.size = mm2px(Vec(3.6f, 3.6f));
		minAngle = -0.83f * PI, maxAngle = 0.83f * PI;
	}
	void draw(const DrawArgs& args) override {
		float r = box.size.x / 2;
		nvgBeginPath(args.vg);
		nvgCircle(args.vg, r, r, r);
		nvgFillColor(args.vg, nvgRGB(0x14, 0x15, 0x19));
		nvgFill(args.vg);
		nvgStrokeColor(args.vg, nvgRGB(0x4a, 0x4c, 0x57));
		nvgStrokeWidth(args.vg, 0.8f);
		nvgStroke(args.vg);
		engine::ParamQuantity* pq = getParamQuantity();
		float v = pq ? pq->getScaledValue() : 0.5f;
		float a = minAngle + (maxAngle - minAngle) * v - PI / 2;
		// the arc from the middle (bipolar)
		float am = -PI / 2;
		nvgBeginPath(args.vg);
		nvgArc(args.vg, r, r, r - 0.8f, std::min(am, a), std::max(am, a), NVG_CW);
		nvgStrokeColor(args.vg, GREEN);
		nvgStrokeWidth(args.vg, 1.3f);
		nvgStroke(args.vg);
		nvgBeginPath(args.vg);
		nvgMoveTo(args.vg, r, r);
		nvgLineTo(args.vg, r + std::cos(a) * (r - 1.5f), r + std::sin(a) * (r - 1.5f));
		nvgStrokeColor(args.vg, nvgRGB(0xf2, 0xf3, 0xf7));
		nvgStrokeWidth(args.vg, 1.2f);
		nvgStroke(args.vg);
	}
};

/** The main display: SUB, BODY, TOP and the sum as they sound (the last voice), the note. */
struct Display : TransparentWidget {
	Beben* module = nullptr;
	float snap[4][Engine::SCOPE] = {};
	int seen = -1;
	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer != 1)
			return;
		NVGcontext* vg = args.vg;
		if (module) {
			int s = module->eng.scopeSeq.load();
			if (s != seen) {
				seen = s;
				std::memcpy(snap, module->eng.scope, sizeof(snap));
			}
		}
		float W = box.size.x, Hh = box.size.y;
		float pw = W / 4.f;
		const char* names[4] = {"SUB", "BODY", "TOP", "SUM"};
		NVGcolor cols[4] = {SUBC, GREEN, TOPC, nvgRGB(0xff, 0xff, 0xff)};
		auto font = gui::boldFont();
		for (int p = 0; p < 4; p++) {
			float x0 = p * pw + mm2px(1.5f), w = pw - mm2px(3.f);
			float y0 = mm2px(3.2f), h = Hh * 0.52f;
			gui::text(vg, font, x0, mm2px(2.6f), names[p], 5.4f, cols[p], NVG_ALIGN_LEFT, 0.8f);
			float pk = 0.05f;
			for (int i = 0; i < Engine::SCOPE; i++)
				pk = std::max(pk, std::fabs(snap[p][i]));
			nvgBeginPath(vg);
			for (int i = 0; i < Engine::SCOPE; i++) {
				float x = x0 + w * i / (Engine::SCOPE - 1);
				float y = y0 + h / 2 - snap[p][i] / pk * h * 0.45f;
				if (i == 0)
					nvgMoveTo(vg, x, y);
				else
					nvgLineTo(vg, x, y);
			}
			nvgStrokeColor(vg, cols[p]);
			nvgStrokeWidth(vg, 1.2f);
			nvgStroke(vg);
		}
		if (module && module->eng.noteVoct > -8.f) {
			char nn[8];
			ggrund::noteName(module->eng.noteVoct, nn);
			float hz = C4 * std::pow(2.f, module->eng.noteVoct);
			gui::text(vg, font, W - mm2px(2.f), Hh - mm2px(1.8f), string::f("%s · %.0f HZ", nn, hz), 5.6f, GREEN,
			          NVG_ALIGN_RIGHT, 0.6f);
		}
	}
};

/** The LFO's rate (synced: the note value) and its shape (a small picture, the name, the moving point). */
struct LfoDisplay : TransparentWidget {
	Beben* module = nullptr;
	bool shape = false;
	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer != 1)
			return;
		NVGcontext* vg = args.vg;
		auto font = gui::boldFont();
		if (!shape) {
			std::string s = "1/8 T";
			if (module) {
				float r = module->params[LFO_RATE].getValue();
				s = module->params[LFO_SYNC].getValue() > 0.5f ? RATE_NAMES[rateIndex(r)] : string::f("%.2f HZ", freeHz(r));
			}
			gui::text(vg, font, box.size.x / 2, box.size.y / 2 + 3.f, s, 8.4f, GREEN, NVG_ALIGN_CENTER, 0.6f);
			return;
		}
		int sh = module ? shapeIndex(module->params[LFO_SHAPE].getValue()) : 0;
		float w = box.size.x - mm2px(2.f), x0 = mm2px(1.f), y0 = mm2px(1.0f), h = box.size.y * 0.52f;
		nvgBeginPath(vg);
		for (int i = 0; i <= 48; i++) {
			float ph = i / 48.f, v;
			switch (sh) {
				case L_TRI: v = 1.f - 4.f * std::fabs(std::fmod(ph + 0.25f, 1.f) - 0.5f); break;
				case L_SAWUP: v = 2.f * ph - 1.f; break;
				case L_SAWDN: v = 1.f - 2.f * ph; break;
				case L_SQUARE: v = ph < 0.5f ? 1.f : -1.f; break;
				case L_SH: v = std::sin(ph * 37.f) > 0.f ? (i % 12 < 6 ? 0.6f : -0.4f) : (i % 12 < 6 ? -0.8f : 0.2f); break;
				default: v = std::sin(2.f * PI * ph);
			}
			float x = x0 + w * ph, y = y0 + h / 2 - v * h * 0.42f;
			if (i == 0)
				nvgMoveTo(vg, x, y);
			else
				nvgLineTo(vg, x, y);
		}
		nvgStrokeColor(vg, GREEN);
		nvgStrokeWidth(vg, 1.1f);
		nvgStroke(vg);
		if (module) { // where the LFO is now
			float v = module->eng.lfoOut;
			float x = x0 + w * module->eng.lfo.phase, y = y0 + h / 2 - v * h * 0.42f;
			nvgBeginPath(vg);
			nvgCircle(vg, x, y, 2.f);
			nvgFillColor(vg, nvgRGB(0xff, 0xff, 0xff));
			nvgFill(vg);
		}
		gui::text(vg, font, box.size.x / 2, box.size.y - mm2px(1.0f), LSHAPE_NAMES[sh], 5.2f, gui::DIM, NVG_ALIGN_CENTER, 0.5f);
	}
};

/** An FX slot's four knob names (they change with the effect). */
struct FxLabels : TransparentWidget {
	Beben* module = nullptr;
	int slot = 0;
	float xs[4] = {};
	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer != 1)
			return;
		int e = module ? clamp((int) std::round(module->params[FX_EFFECT + slot].getValue()), 0, NUM_EFFECTS - 1)
		               : (int) (slot == 0 ? E_DRIVE : slot == 1 ? E_EQ : slot == 2 ? E_MOD : E_DYN);
		for (int k = 0; k < 4; k++)
			gui::text(args.vg, gui::boldFont(), xs[k], box.size.y / 2 + 1.8f, KNOB_NAMES[e][k], 4.6f, gui::TXT,
			          NVG_ALIGN_CENTER, 0.5f);
	}
};

struct BebenWidget : ModuleWidget {
	BebenWidget(Beben* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Beben.svg")));
		auto P = [](const float* p) { return mm2px(Vec(p[0], p[1])); };
		auto box = [](Widget* w, const float* f) {
			w->box.pos = mm2px(Vec(f[0], f[1]));
			w->box.size = mm2px(Vec(f[2], f[3]));
		};
		follow::addStrip(this, module, {P(L::VOCT), P(L::GATE), P(L::VEL), P(L::ACC), P(L::SLIDE), P(L::CLOCK), P(L::RESET)});

		Display* d = new Display;
		d->module = module;
		box(d, L::DISPLAY);
		addChild(d);
		ModeSwitch* ms = createParam<ModeSwitch>(Vec(), module, VMODE);
		box(ms, L::VMODEF);
		addParam(ms);

		genra_presets::PresetField* pf = createWidget<genra_presets::PresetField>(Vec());
		box(pf, L::PRESETF);
		pf->bank = module ? &module->bank : nullptr;
		pf->module = module;
		pf->paramId = Beben::PRESETSEL_PARAM;
		pf->accent = GREEN;
		pf->sample = "808 BOOM";
		addChild(pf);

		auto choice = [&](const float* f, int id, std::function<int()> count, std::function<std::string(int)> name,
		                  const std::string& title, NVGcolor col, float size) {
			ChoiceField* c = createParam<ChoiceField>(Vec(), module, id);
			box(c, f);
			c->count = count, c->name = name, c->title = title, c->col = col, c->size = size;
			addParam(c);
			return c;
		};
		Beben* m = module;
		choice(L::MODEL0, SUB_MODEL, []() { return (int) NUM_SUB; }, [](int i) { return std::string(SUB_NAMES[i]); }, "SUB model", gui::TXT, 6.4f);
		choice(L::MODEL1, BODY_MODEL, []() { return (int) NUM_BODY; }, [](int i) { return std::string(BODY_NAMES[i]); }, "BODY model", gui::TXT, 6.4f);
		ChoiceField* tf = choice(L::MODEL2, TOP_MODEL, []() { return (int) NUM_TOP; },
		                         [=](int i) {
			                         if (i == T_WAVETABLE && m && !m->wtName.empty())
				                         return std::string("WT · ") + m->wtName;
			                         return std::string(TOP_NAMES[i]);
		                         },
		                         "TOP model", gui::TXT, 6.4f);
		(void) tf;
		choice(L::FTYPEF, FTYPE, []() { return (int) gmono::NUM_FILTERS; },
		       [](int i) { return std::string(gmono::FILTER_NAMES[i]); }, "Filter type", gui::TXT, 6.6f);
		for (int i = 0; i < 3; i++) {
			choice(L::DEST_T[i], LFO_DEST + i, []() { return (int) NUM_TARGETS; },
			       [](int t) { return std::string("› ") + TARGET_NAMES[t]; }, string::f("LFO target %d", i + 1), gui::TXT, 4.2f);
			MiniKnob* mk = createParamCentered<MiniKnob>(P(L::AMT_T[i]), module, LFO_AMT + i);
			addParam(mk);
		}
		addParam(createParamCentered<GTrimpot>(P(L::LFO_RATE), module, LFO_RATE));
		addParam(createParamCentered<GTrimpot>(P(L::LFO_SHAPE), module, LFO_SHAPE));
		LatchKey* sync = createParam<LatchKey>(Vec(), module, LFO_SYNC);
		box(sync, L::SYNCB);
		sync->label = "SYNC";
		sync->size = 5.2f;
		addParam(sync);
		LfoDisplay* rd = new LfoDisplay;
		rd->module = module;
		box(rd, L::RATEF);
		addChild(rd);
		LfoDisplay* sd = new LfoDisplay;
		sd->module = module, sd->shape = true;
		box(sd, L::SHAPEF);
		addChild(sd);

		// the layers
		const float* small[] = {L::SUB_LEVEL, L::SUB_TONE, L::SUB_OCT, L::SUB_SHAPE, L::SUB_DRIVE, L::SUB_PENV,
		                        L::BODY_LEVEL, L::BODY_TONE, L::BODY_OCT, L::BODY_DETUNE, L::BODY_CHAR, L::BODY_FSEND,
		                        L::TOP_LEVEL, L::TOP_TONE, L::TOP_OCT, L::TOP_GROWL, L::TOP_MOTION, L::TOP_FSEND};
		const int smallId[] = {SUB_LEVEL, SUB_TONE, SUB_OCT, SUB_SHAPE, SUB_DRIVE, SUB_PENV,
		                       BODY_LEVEL, BODY_TONE, BODY_OCT, BODY_DETUNE, BODY_CHAR, BODY_FSEND,
		                       TOP_LEVEL, TOP_TONE, TOP_OCT, TOP_GROWL, TOP_MOTION, TOP_FSEND};
		for (int i = 0; i < 18; i++)
			addParam(createParamCentered<GSmallKnob>(P(small[i]), module, smallId[i]));
		// filter, envelopes
		addParam(createParamCentered<GKnob>(P(L::CUTOFF), module, CUTOFF));
		const float* trims[] = {L::RES, L::FENV, L::FDRIVE, L::KEY, L::AA, L::AD, L::AS, L::AR, L::GLIDE,
		                        L::FA, L::FD, L::FS, L::FR, L::FVEL,
		                        L::MACRO_FX1, L::MACRO_FX2, L::MACRO_FX3, L::MACRO_FX4, L::MACRO_SUBFX, L::MACRO_WET};
		const int trimId[] = {RES, FENV, FDRIVE, KEY, AA, AD, AS, AR, GLIDE, FA, FD, FS, FR, FVEL,
		                      MACRO_FX, MACRO_FX2, MACRO_FX3, MACRO_FX4, MACRO_SUBFX, MACRO_WET};
		for (int i = 0; i < 20; i++)
			addParam(createParamCentered<GTrimpot>(P(trims[i]), module, trimId[i]));
		// the FX slots
		for (int s = 0; s < 4; s++) {
			LatchKey* on = createParam<LatchKey>(Vec(), module, FX_ON + s);
			box(on, L::FXON_T[s]);
			on->label = string::f("%d", s + 1);
			on->lit = FXDARK;
			on->size = 6.4f;
			addParam(on);
			ChoiceField* ef = choice(L::EFFECT_T[s], FX_EFFECT + s, []() { return (int) NUM_EFFECTS; },
			                         [](int i) { return std::string(EFFECT_NAMES[i]); }, string::f("FX %d effect", s + 1),
			                         nvgRGB(0xcf, 0xe9, 0xa8), 6.2f);
			// a new effect in the slot: its first type and its knobs' defaults
			ef->onSet = [=](int e, history::ComplexAction* ca) {
				if (!m)
					return;
				auto setp = [&](int id, float to) {
					history::ParamChange* h = new history::ParamChange;
					h->moduleId = m->id, h->paramId = id, h->oldValue = m->params[id].getValue(), h->newValue = to;
					m->params[id].setValue(to);
					ca->push(h);
				};
				setp(FX_TYPE + s, 0.f);
				for (int k = 0; k < 4; k++)
					setp(FX_K + s * 4 + k, KNOB_DEFAULTS[e][k]);
				setp(FX_ON + s, 1.f);
			};
			choice(L::TYPE_T[s], FX_TYPE + s,
			       [=]() { return m ? TYPE_COUNT[clamp((int) std::round(m->params[FX_EFFECT + s].getValue()), 0, NUM_EFFECTS - 1)] : 1; },
			       [=](int t) {
				       int e = m ? clamp((int) std::round(m->params[FX_EFFECT + s].getValue()), 0, NUM_EFFECTS - 1) : 0;
				       return std::string(TYPE_NAMES[e][clamp(t, 0, TYPE_COUNT[e] - 1)]);
			       },
			       string::f("FX %d type", s + 1), gui::TXT, 6.0f);
			FxLabels* fl = new FxLabels;
			fl->module = module, fl->slot = s;
			box(fl, L::FXLABELS_T[s]);
			for (int k = 0; k < 4; k++) {
				addParam(createParamCentered<GTrimpot>(P(L::FXK_T[s][k]), module, FX_K + s * 4 + k));
				fl->xs[k] = mm2px(L::FXK_T[s][k][0] - L::FXLABELS_T[s][0]);
			}
			addChild(fl);
		}
		// jacks
		const float* ins[] = {L::VOCT, L::GATE, L::VEL, L::ACC, L::SLIDE, L::CLOCK, L::RESET, L::CV_SUB, L::CV_BODY,
		                      L::CV_TOP, L::CV_TONE, L::CV_CUT, L::CV_RES, L::CV_FX1, L::CV_FX2, L::CV_FX3, L::CV_FX4,
		                      L::EXT_L, L::EXT_R};
		for (int i = 0; i < Beben::NUM_INPUTS; i++)
			addInput(createInputCentered<PJ301MPort>(P(ins[i]), module, i));
		const float* outs[] = {L::OUT_ENV, L::OUT_SUB, L::OUT_L, L::OUT_R};
		for (int i = 0; i < Beben::NUM_OUTPUTS; i++)
			addOutput(createOutputCentered<PJ301MPort>(P(outs[i]), module, i));
	}

	void step() override {
		ModuleWidget::step();
		if (Beben* m = dynamic_cast<Beben*>(module))
			m->wtStep();
	}

	void appendContextMenu(Menu* menu) override {
		Beben* m = dynamic_cast<Beben*>(module);
		if (!m)
			return;
		m->fol.appendMenu(menu, m);
		menu->addChild(new MenuSeparator);
		genra_presets::appendMenu(menu, &m->bank);
		menu->addChild(new MenuSeparator);
		menu->addChild(createMenuLabel("WAVETABLES (TOP › WAVETABLE; MOTION chooses)"));
		loadSettings();
		menu->addChild(createMenuLabel(wtDir().empty() ? "Folder: not chosen (the 5 built-in tables)" : "Folder: " + wtDir()));
		menu->addChild(createMenuItem(wtDir().empty() ? "Choose the wavetable folder …" : "Choose another folder …", "", [=]() {
			char* p = osdialog_file(OSDIALOG_OPEN_DIR, wtDir().empty() ? nullptr : wtDir().c_str(), nullptr, nullptr);
			if (p) {
				wtDir() = p;
				std::free(p);
				saveSettings();
				m->rescanTables();
			}
		}));
		menu->addChild(createMenuItem("Read the folder again", string::f("%d tables", m->wtCount()), [=]() { m->rescanTables(); }));
		if (!wtDir().empty())
			menu->addChild(createMenuItem("Open the folder", "", []() { system::openDirectory(wtDir()); }));
	}
};

} // namespace beben

Model* modelBeben = createModel<beben::Beben, beben::BebenWidget>("Beben");
