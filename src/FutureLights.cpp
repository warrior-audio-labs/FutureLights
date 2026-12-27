#include "plugin.hpp"
#include "SessionLightsExpanderMessage.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <string>
#include <vector>

// Standard module-menu shortcut fallback for keyboard/RackAccess users.
// RackAccess normally handles Command+Enter (Control+Enter on macOS); if its
// key hook is inactive or throws while building a menu, Rack's own key
// dispatch reaches the module widget and opens the same context menu.
static bool warriorIsModuleMenuKey(int key, int mods, int action) {
	if (action != GLFW_PRESS || (key != GLFW_KEY_ENTER && key != GLFW_KEY_KP_ENTER))
		return false;
	int m = mods & RACK_MOD_MASK;
	if (m == RACK_MOD_CTRL)
		return true;
#if defined ARCH_MAC
	if (m == GLFW_MOD_CONTROL)
		return true;
#endif
	return false;
}


// FutureLights (Warrior Audio Labs): accessible sixteen-layer
// matrix-loop sequencer in the TENORI-ON tradition (sequencer
// aspect only). Six fixed performance modes over 16 layers x
// 16 blocks, global 9-scale system, per-layer pitch/gate pairs
// plus a polyphonic sum. Clean-room implementation from the
// published Yamaha manual's behaviour descriptions.

static float flSan(float v) { return std::isfinite(v) ? v : 0.f; }
static float flClamp01(float v) { return v < 0.f ? 0.f : (v > 1.f ? 1.f : v); }
static int flClampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
static float flClampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
static bool flParseFloat(const std::string& s, float* out) {
	const char* c = s.c_str();
	while (*c && !((*c >= '0' && *c <= '9') || *c == '-' || *c == '+')) c++;
	if (!*c) return false;
	char* end = nullptr;
	float v = std::strtof(c, &end);
	if (end == c || !std::isfinite(v)) return false;
	*out = v;
	return true;
}

struct ScaleDef { const char* name; int intervals[7]; int count; };
static const ScaleDef FL_SCALES[9] = {
	{"Ionian", {0, 2, 4, 5, 7, 9, 11}, 7},
	{"Dorian", {0, 2, 3, 5, 7, 9, 10}, 7},
	{"Phrygian", {0, 1, 3, 5, 7, 8, 10}, 7},
	{"Lydian", {0, 2, 4, 6, 7, 9, 11}, 7},
	{"Mixolydian", {0, 2, 4, 5, 7, 9, 10}, 7},
	{"Aeolian", {0, 2, 3, 5, 7, 8, 10}, 7},
	{"Locrian", {0, 1, 3, 5, 6, 8, 10}, 7},
	{"Chromatic", {0, 1, 2, 3, 4, 5, 6}, 16},
	{"Okinawa", {0, 4, 5, 7, 11, 0, 0}, 5},
};
// Colundi absolute pitches (Tubbutec list from colundi.net, as in
// Quant8; cents from the 10.8 Hz base, implicit 0 prepended).
// FutureLights rows 0..15 map to table degrees 13..28 (top row =
// the 440 Hz reference degree).
static const float FL_COLUNDI_CENTS[38] = {
	0.f, 1933.72165f, 1975.19032f, 2818.08037f, 3043.26348f, 3053.18462f, 3235.58833f,
	3322.40934f, 3530.49603f, 3825.15240f, 3937.54333f, 4018.08037f, 4520.05553f,
	4530.03723f, 4792.57023f, 5141.00234f, 5227.73258f, 5533.72165f, 5714.15694f,
	5981.87173f, 6235.67666f, 6270.30249f, 6287.35912f, 6295.82483f, 6308.44628f,
	6320.97637f, 6325.13300f, 6340.92007f, 6418.08037f, 6449.27462f, 6733.72165f,
	7039.49833f, 7064.05526f, 7184.40092f, 7562.10026f, 7618.08037f, 7927.15150f,
	12141.34485f
};
static const float FL_COLUNDI_BASE_VOLTS = -4.5984003f; // log2(10.8 / 261.6255653)
static int flDegreeSemi(int scaleIdx, int degree) {
	scaleIdx = flClampi(scaleIdx, 0, 9);
	if (scaleIdx >= 9) return flClampi(degree, 0, 15); // Colundi handled in cents
	degree = flClampi(degree, 0, 15);
	const ScaleDef& s = FL_SCALES[scaleIdx];
	if (s.count >= 16) return degree;
	int n = s.count;
	return (degree / n) * 12 + s.intervals[degree % n];
}
static std::string flNoteName(int midi) {
	static const char* names[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
	int m = flClampi(midi, 0, 127);
	return string::f("%s%d", names[m % 12], m / 12 + 1);
}
static const char* flModeName(int layer) {
	if (layer < 7) return "Score";
	if (layer < 11) return "Random";
	if (layer < 13) return "Draw";
	if (layer == 13) return "Bounce";
	if (layer == 14) return "Push";
	return "Solo";
}

struct FutureLights;

// Pool field kinds (editor pool formatting + load/store mapping).
enum PoolField {
	FL_NONE = -1, FL_GATE_MS, FL_LOOPSPEED, FL_OCTAVE, FL_LOOPSTART, FL_LOOPEND,
	FL_OUTPUTMODE, FL_CHOK, FL_NOTEVAL,
	FL_MINOCT, FL_MAXOCT,
	FL_POINTIDX, FL_ROWDEG, FL_COL, FL_EVENTIDX, FL_STEP, FL_DURATION,
	FL_ENTRYCOL, FL_ENTRYROW, FL_NOTEONOFF
};

struct FLPoolKnobQuantity : ParamQuantity {
	int slot = 1;
	std::string getLabel() override;
	std::string getDisplayValueString() override;
};
struct FLPoolSelectQuantity : ParamQuantity {
	int slot = 1;
	std::string getLabel() override;
	std::string getDisplayValueString() override;
	void setDisplayValueString(std::string s) override;
	float maxValueFor() { return 0.f; }
};
struct FLPoolSwitchQuantity : ParamQuantity {
	std::string getLabel() override;
	std::string getDisplayValueString() override;
	void setDisplayValueString(std::string s) override;
};

struct FLStepColQuantity : ParamQuantity {
	std::string getDisplayValueString() override;
};
struct FLRowQuantity : ParamQuantity {
	std::string getDisplayValueString() override;
};
struct FLPositionQuantity : ParamQuantity {
	std::string getDisplayValueString() override;
	float getDisplayValue() override { return 0.f; }
	void setDisplayValue(float v) override {}
};

struct FutureLights : Module {
	enum ParamId {
		RUN_SWITCH_PARAM, BPM_KNOB_PARAM, SCALE_SELECTOR_PARAM, TRANSPOSE_KNOB_PARAM,
		BLOCK_SELECTOR_PARAM, POSITION_STATUS_PARAM,
		LAYER_SELECTOR_PARAM, STEP_COLUMN_SELECTOR_PARAM, ROW_SELECTOR_PARAM, SECTION_SELECTOR_PARAM,
		EDITOR_SELECT_1_PARAM, EDITOR_SELECT_2_PARAM, EDITOR_SELECT_3_PARAM,
		EDITOR_SWITCH_1_PARAM,
		EDITOR_KNOB_1_PARAM, EDITOR_KNOB_2_PARAM, EDITOR_KNOB_3_PARAM, EDITOR_KNOB_4_PARAM,
		EDITOR_KNOB_5_PARAM, EDITOR_KNOB_6_PARAM, EDITOR_KNOB_7_PARAM,
		MUTE_1_PARAM, MUTE_2_PARAM, MUTE_3_PARAM, MUTE_4_PARAM, MUTE_5_PARAM, MUTE_6_PARAM,
		MUTE_7_PARAM, MUTE_8_PARAM, MUTE_9_PARAM, MUTE_10_PARAM, MUTE_11_PARAM, MUTE_12_PARAM,
		MUTE_13_PARAM, MUTE_14_PARAM, MUTE_15_PARAM, MUTE_16_PARAM,
		DRAW1_RECORD_PARAM, DRAW2_RECORD_PARAM,
		PUSH_PITCH_SELECTOR_PARAM, PUSH_HOLD_PARAM,
		SOLO_PITCH_SELECTOR_PARAM, SOLO_INTERVAL_SELECTOR_PARAM, SOLO_HOLD_PARAM,
		SWING_KNOB_PARAM,
		PARAMS_LEN
	};
	enum InputId {
		CLOCK_INPUT, BLOCK_CV_INPUT,
		DRAW1_PITCH_INPUT, DRAW1_GATE_INPUT, DRAW2_PITCH_INPUT, DRAW2_GATE_INPUT,
		PUSH_PITCH_INPUT, PUSH_GATE_INPUT, SOLO_PITCH_INPUT, SOLO_GATE_INPUT,
		INPUTS_LEN
	};
	enum OutputId {
		LAYER1_PITCH_OUTPUT, LAYER2_PITCH_OUTPUT, LAYER3_PITCH_OUTPUT, LAYER4_PITCH_OUTPUT,
		LAYER5_PITCH_OUTPUT, LAYER6_PITCH_OUTPUT, LAYER7_PITCH_OUTPUT, LAYER8_PITCH_OUTPUT,
		LAYER9_PITCH_OUTPUT, LAYER10_PITCH_OUTPUT, LAYER11_PITCH_OUTPUT, LAYER12_PITCH_OUTPUT,
		LAYER13_PITCH_OUTPUT, LAYER14_PITCH_OUTPUT, LAYER15_PITCH_OUTPUT, LAYER16_PITCH_OUTPUT,
		LAYER1_GATE_OUTPUT, LAYER2_GATE_OUTPUT, LAYER3_GATE_OUTPUT, LAYER4_GATE_OUTPUT,
		LAYER5_GATE_OUTPUT, LAYER6_GATE_OUTPUT, LAYER7_GATE_OUTPUT, LAYER8_GATE_OUTPUT,
		LAYER9_GATE_OUTPUT, LAYER10_GATE_OUTPUT, LAYER11_GATE_OUTPUT, LAYER12_GATE_OUTPUT,
		LAYER13_GATE_OUTPUT, LAYER14_GATE_OUTPUT, LAYER15_GATE_OUTPUT, LAYER16_GATE_OUTPUT,
		POLY_PITCH_OUTPUT, POLY_GATE_OUTPUT, PUSH_EVOLVE_OUTPUT,
		LAYER1_ACCENT_OUTPUT, LAYER2_ACCENT_OUTPUT, LAYER3_ACCENT_OUTPUT, LAYER4_ACCENT_OUTPUT,
		LAYER5_ACCENT_OUTPUT, LAYER6_ACCENT_OUTPUT, LAYER7_ACCENT_OUTPUT, LAYER8_ACCENT_OUTPUT,
		LAYER9_ACCENT_OUTPUT, LAYER10_ACCENT_OUTPUT, LAYER11_ACCENT_OUTPUT, LAYER12_ACCENT_OUTPUT,
		LAYER13_ACCENT_OUTPUT, LAYER14_ACCENT_OUTPUT, LAYER15_ACCENT_OUTPUT, LAYER16_ACCENT_OUTPUT,
		OUTPUTS_LEN
	};
	enum LightId { LIGHTS_LEN };

	struct RandPoint { int row; int col; };
	struct DrawEvent { int step; int row; int dur; };
	struct LayerSettings {
		float gateMs = 100.f;
		int loopSpeedIdx = 2; // 0=1(quarter) 1=2(eighth) 2=4(sixteenth) 3=8(32nd)
		int octave = 0;
		int loopStart = 1;
		int loopEnd = 16;
		int outputMode = 0; // 0 Pitch/Gate, 1 Drum (trigger gates, held tuning pitch)
		int chokeGroup = 0; // 0 none, 1..3 choke groups
		int minOctave = -2; // clamp output pitch range
		int maxOctave = 2;
	};
	struct BlockData {
		float tempo = 75.f;
		int8_t score[7][16][16] = {}; // [layer][step][row]: 0 off 1 on 2 ghost 3 accent
		std::vector<RandPoint> randomPts[4];
		std::vector<DrawEvent> drawEvts[2];
		int bounceEntry[16] = {};
	};
	BlockData blocks[16];
	LayerSettings layerSet[16];

	int curBlock = 0;
	int curLayer = 0;
	int curSection = 0;
	int curStepCol = 0;
	int curRow = 0;
	int lastBlock = -1, lastLayer = -1, lastSection = -1, lastStepCol = -1, lastRow = -1;
	int appendRow = -1, appendCol = -1, appendStep = -1, appendDur = -1;
	float lastPool[11] = {};
	std::recursive_mutex dataMutex;
	std::string positionText = "Stopped";

	struct LayerState {
		int stepPos = 0;
		float stepAcc = 0.f;
		int gateRemain = 0;
		float pitchV = 0.f;
		int randIdx = 0;
		int randDelay = 0;
		int bouncePos[16] = {};
		int bounceDir[16] = {};
		float pushEvolve = 0.f;
		bool pushLatched = false;
		float pushPitchV = 0.f;
		bool pushPrevActive = false;
		long holdSamples = 0;
		float soloTimer = 0.f;
		bool recActive = false;
		int recStartStep = 0;
		int recRow = 0;
		bool prevGateInput = false;
		float accentVolts = 6.f; // hit level while gate sounds (ghost 3 / on 6 / accent 10)
		int swingFlip = 0;
	};
	LayerState lstate[16];
	struct PolyNote { bool active = false; int layer = -1; float pitch = 0.f; int remain = 0; uint64_t started = 0; };
	PolyNote polyNotes[16] = {};
	uint64_t allocCounter = 0;
	dsp::SchmittTrigger clockTrig;
	double clockInterval = 0.5 * 44100.0;
	double sinceClock = 0.0;
	bool clockSeeded = false;
	double timeSec = 0.0;

	float paramVal(int id) { return flSan(params[id].getValue()); }
	int scaleIdx() { return flClampi((int) std::round(paramVal(SCALE_SELECTOR_PARAM)), 0, 9); }
	bool isColundi() { return scaleIdx() == 9; }
	int transposeSemi() { return flClampi((int) std::round(paramVal(TRANSPOSE_KNOB_PARAM)), -7, 8); }
	int rowMidi(int layer, int degree) {
		int oct = (layer >= 0 && layer < 16) ? layerSet[layer].octave : 0;
		return 60 + flDegreeSemi(scaleIdx(), degree) + oct * 12 + transposeSemi();
	}
	float rowVolts(int layer, int degree) {
		float v;
		if (isColundi()) {
			int oct = (layer >= 0 && layer < 16) ? layerSet[layer].octave : 0;
			float cents = FL_COLUNDI_CENTS[13 + flClampi(degree, 0, 15)];
			v = FL_COLUNDI_BASE_VOLTS + cents / 1200.f + (float) oct + (float) transposeSemi() / 12.f;
		} else {
			v = (float)(rowMidi(layer, degree) - 60) / 12.f;
		}
		if (layer >= 0 && layer < 16) {
			int minO = flClampi(layerSet[layer].minOctave, -5, 5);
			int maxO = flClampi(layerSet[layer].maxOctave, -5, 5);
			if (maxO < minO) maxO = minO;
			float t = (float) transposeSemi() / 12.f;
			float lo = (float) minO + t;
			float hi = (float) (maxO + 1) + t - (1.f / 120.f); // include up to top of max octave
			v = flClampf(v, lo, hi);
		}
		return v;
	}
	std::string rowName(int layer, int degree) {
		degree = flClampi(degree, 0, 15);
		if (isColundi()) {
			float hz = 261.6255653f * std::pow(2.f, rowVolts(layer, degree));
			if (!std::isfinite(hz) || hz <= 0.f) hz = 440.f;
			return hz < 100.f ? string::f("%.1f Hz", (double) hz) : string::f("%.0f Hz", (double) hz);
		}
		return flNoteName(rowMidi(layer, degree));
	}

	int poolField(int layer, int section, int kind, int slot) {
		if (section == 1) { // Layer Settings
			if (kind == 1 && slot == 1) return FL_LOOPSPEED;
			if (kind == 1 && slot == 2) return FL_OCTAVE;
			if (kind == 1 && slot == 3) return layer < 7 ? FL_LOOPSTART : FL_NONE;
			if (kind == 0 && slot == 1) return FL_GATE_MS;
			if (kind == 0 && slot == 2) return layer < 7 ? FL_LOOPEND : FL_NONE;
			if (kind == 0 && slot == 3) return FL_CHOK;
			if (kind == 0 && slot == 4) return FL_MINOCT;
			if (kind == 0 && slot == 5) return FL_MAXOCT;
			if (kind == 2) return FL_OUTPUTMODE;
			return FL_NONE;
		}
		// Mode Data (section 0)
		if (layer < 7) return kind == 2 ? FL_NOTEVAL : FL_NONE; // Score
		if (layer < 11) { // Random: Step/Column selector = point index, Row selector = point row
			if (kind == 1 && slot == 3) return FL_COL;
			return FL_NONE;
		}
		if (layer < 13) { // Draw: Step/Column = event index, Row = event row
			if (kind == 1 && slot == 2) return FL_STEP;
			if (kind == 0 && slot == 1) return FL_DURATION;
			return FL_NONE;
		}
		if (layer == 13) { // Bounce: Step/Column = column, Row = entry row
			return FL_NONE;
		}
		return FL_NONE; // Push/Solo: strip controls govern
	}

	static float gateMsToFrac(float ms) {
		float lo = std::log(10.f), hi = std::log(9990.f);
		return flClamp01((std::log(flClampf(ms, 10.f, 9990.f)) - lo) / (hi - lo));
	}
	static float fracToGateMs(float f) { return 10.f * std::pow(999.f, flClamp01(f)); }

	static int poolParamId(int kind, int slot) {
		if (kind == 1) return EDITOR_SELECT_1_PARAM + slot - 1;
		if (kind == 2) return EDITOR_SWITCH_1_PARAM;
		return EDITOR_KNOB_1_PARAM + slot - 1;
	}
	int poolIds[11];

	FutureLights() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configSwitch(RUN_SWITCH_PARAM, 0.f, 1.f, 1.f, "Run", {"Off", "On"});
		configParam(BPM_KNOB_PARAM, 40.f, 240.f, 75.f, "BPM", " BPM");
		configParam(SWING_KNOB_PARAM, 0.f, 75.f, 0.f, "Swing", "%");
		{
			std::vector<std::string> labels;
			for (auto& s : FL_SCALES) labels.push_back(s.name);
			labels.push_back("Colundi");
			configSwitch(SCALE_SELECTOR_PARAM, 0.f, 9.f, 0.f, "Scale", labels);
		}
		configParam(TRANSPOSE_KNOB_PARAM, -7.f, 8.f, 0.f, "Transpose", " semitones");
		getParamQuantity(TRANSPOSE_KNOB_PARAM)->snapEnabled = true;
		{
			std::vector<std::string> labels;
			for (int i = 1; i <= 16; i++) labels.push_back(string::f("Block %d", i));
			configSwitch(BLOCK_SELECTOR_PARAM, 0.f, 15.f, 0.f, "Block", labels);
		}
		configParam<FLPositionQuantity>(POSITION_STATUS_PARAM, 0.f, 0.f, 0.f, "Playback Position");
		paramQuantities[POSITION_STATUS_PARAM]->snapEnabled = true;
		{
			std::vector<std::string> labels;
			for (int i = 0; i < 16; i++) labels.push_back(string::f("Layer %d %s", i + 1, flModeName(i)));
			configSwitch(LAYER_SELECTOR_PARAM, 0.f, 15.f, 0.f, "Layer", labels);
		}
		configParam<FLStepColQuantity>(STEP_COLUMN_SELECTOR_PARAM, 0.f, 63.f, 0.f, "Step / Column / Point");
		getParamQuantity(STEP_COLUMN_SELECTOR_PARAM)->snapEnabled = true;
		configParam<FLRowQuantity>(ROW_SELECTOR_PARAM, 0.f, 16.f, 0.f, "Row");
		getParamQuantity(ROW_SELECTOR_PARAM)->snapEnabled = true;
		configSwitch(SECTION_SELECTOR_PARAM, 0.f, 1.f, 0.f, "Section", {"Mode Data", "Layer Settings"});
		configParam<FLPoolSelectQuantity>(EDITOR_SELECT_1_PARAM, 0.f, 3.f, 0.f, "Editor Selector 1");
		configParam<FLPoolSelectQuantity>(EDITOR_SELECT_2_PARAM, -5.f, 15.f, 0.f, "Editor Selector 2");
		configParam<FLPoolSelectQuantity>(EDITOR_SELECT_3_PARAM, 0.f, 15.f, 0.f, "Editor Selector 3");
		for (int s = 1; s <= 3; s++) {
			getParamQuantity(EDITOR_SELECT_1_PARAM + s - 1)->snapEnabled = true;
			if (auto* q = dynamic_cast<FLPoolSelectQuantity*>(getParamQuantity(EDITOR_SELECT_1_PARAM + s - 1))) q->slot = s;
		}
		configParam<FLPoolSwitchQuantity>(EDITOR_SWITCH_1_PARAM, 0.f, 3.f, 0.f, "Editor Switch");
		getParamQuantity(EDITOR_SWITCH_1_PARAM)->snapEnabled = true;
		for (int k = 1; k <= 7; k++) {
			float minV = 0.f, maxV = 16.f, defV = 0.f;
			if (k == 4 || k == 5) { minV = -5.f; maxV = 5.f; defV = (k == 4) ? -5.f : 5.f; }
			configParam<FLPoolKnobQuantity>(EDITOR_KNOB_1_PARAM + k - 1, minV, maxV, defV, "Editor Control");
			getParamQuantity(EDITOR_KNOB_1_PARAM + k - 1)->snapEnabled = true;
			if (auto* q = dynamic_cast<FLPoolKnobQuantity*>(getParamQuantity(EDITOR_KNOB_1_PARAM + k - 1))) q->slot = k;
		}
		poolIds[0] = EDITOR_SELECT_1_PARAM; poolIds[1] = EDITOR_SELECT_2_PARAM; poolIds[2] = EDITOR_SELECT_3_PARAM;
		poolIds[3] = EDITOR_SWITCH_1_PARAM;
		for (int k = 0; k < 7; k++) poolIds[4 + k] = EDITOR_KNOB_1_PARAM + k;
		for (int i = 0; i < 16; i++)
			configSwitch(MUTE_1_PARAM + i, 0.f, 1.f, 0.f, string::f("Layer %d Mute", i + 1), {"Off", "On"});
		configSwitch(DRAW1_RECORD_PARAM, 0.f, 1.f, 0.f, "Draw 1 Record", {"Off", "On"});
		configSwitch(DRAW2_RECORD_PARAM, 0.f, 1.f, 0.f, "Draw 2 Record", {"Off", "On"});
		configParam<FLRowQuantity>(PUSH_PITCH_SELECTOR_PARAM, 0.f, 15.f, 7.f, "Push Pitch");
		getParamQuantity(PUSH_PITCH_SELECTOR_PARAM)->snapEnabled = true;
		configSwitch(PUSH_HOLD_PARAM, 0.f, 1.f, 0.f, "Push Hold", {"Off", "On"});
		configParam<FLRowQuantity>(SOLO_PITCH_SELECTOR_PARAM, 0.f, 15.f, 7.f, "Solo Pitch");
		getParamQuantity(SOLO_PITCH_SELECTOR_PARAM)->snapEnabled = true;
		configSwitch(SOLO_INTERVAL_SELECTOR_PARAM, 0.f, 14.f, 3.f, "Solo Interval",
			{"1/8 step", "1/4 step", "1/2 step", "1 step", "2 steps", "3 steps", "4 steps", "6 steps", "8 steps", "12 steps", "16 steps (1 bar)", "24 steps", "32 steps", "48 steps", "64 steps"});
		configSwitch(SOLO_HOLD_PARAM, 0.f, 1.f, 0.f, "Solo Hold", {"Off", "On"});
		configInput(CLOCK_INPUT, "Clock Input");
		configInput(BLOCK_CV_INPUT, "Block CV Input");
		configInput(DRAW1_PITCH_INPUT, "Draw 1 Pitch Input");
		configInput(DRAW1_GATE_INPUT, "Draw 1 Gate Input");
		configInput(DRAW2_PITCH_INPUT, "Draw 2 Pitch Input");
		configInput(DRAW2_GATE_INPUT, "Draw 2 Gate Input");
		configInput(PUSH_PITCH_INPUT, "Push Pitch Input");
		configInput(PUSH_GATE_INPUT, "Push Gate Input");
		configInput(SOLO_PITCH_INPUT, "Solo Pitch Input");
		configInput(SOLO_GATE_INPUT, "Solo Gate Input");
		for (int i = 0; i < 16; i++) {
			configOutput(LAYER1_PITCH_OUTPUT + i, string::f("Layer %d Pitch Output", i + 1));
			configOutput(LAYER1_GATE_OUTPUT + i, string::f("Layer %d Gate Output", i + 1));
		}
		configOutput(POLY_PITCH_OUTPUT, "Poly Pitch Output");
		configOutput(POLY_GATE_OUTPUT, "Poly Gate Output");
		configOutput(PUSH_EVOLVE_OUTPUT, "Push Evolve CV Output");
		for (int i = 0; i < 16; i++)
			configOutput(LAYER1_ACCENT_OUTPUT + i, string::f("Layer %d Accent Output", i + 1));

		for (int l = 0; l < 16; l++) {
			layerSet[l] = LayerSettings();
			if (l == 13) layerSet[l].loopSpeedIdx = 3; // Bounce default 32nds (manual)
		}
		rightExpander.producerMessage = new SessionLightsMsg();
		rightExpander.consumerMessage = new SessionLightsMsg();
		resetLayerStates();
		loadPool();
		snapshotPool();
	}

	~FutureLights() {
		delete reinterpret_cast<SessionLightsMsg*>(rightExpander.producerMessage);
		delete reinterpret_cast<SessionLightsMsg*>(rightExpander.consumerMessage);
		rightExpander.producerMessage = nullptr;
		rightExpander.consumerMessage = nullptr;
	}

	void resetLayerStates() {
		for (auto& st : lstate) {
			st = LayerState();
			for (int c = 0; c < 16; c++) { st.bouncePos[c] = 16; st.bounceDir[c] = -1; }
		}
		for (auto& pn : polyNotes) pn = PolyNote();
		allocCounter = 0;
	}

	// ---- Editor load/store ----
	void loadPool() {
		LayerSettings& ls = layerSet[curLayer];
		if (curSection == 1) {
			params[poolParamId(1, 1)].setValue((float) ls.loopSpeedIdx);
			params[poolParamId(1, 2)].setValue((float) ls.octave);
			params[poolParamId(1, 3)].setValue((float) (ls.loopStart - 1));
			params[poolParamId(0, 1)].setValue(gateMsToFrac(ls.gateMs));
			params[poolParamId(0, 2)].setValue((float) ls.loopEnd);
			params[poolParamId(0, 3)].setValue((float) ls.chokeGroup);
			params[poolParamId(0, 4)].setValue((float) ls.minOctave);
			params[poolParamId(0, 5)].setValue((float) ls.maxOctave);
			params[EDITOR_SWITCH_1_PARAM].setValue((float) ls.outputMode);
			return;
		}
		// Mode Data
		if (curLayer < 7) {
			int lvl = blocks[curBlock].score[curLayer][flClampi(curStepCol, 0, 15)][flClampi(curRow, 0, 15)];
			params[EDITOR_SWITCH_1_PARAM].setValue((float) flClampi(lvl, 0, 3));
		} else if (curLayer < 11) {
			auto& pts = blocks[curBlock].randomPts[curLayer - 7];
			int idx = flClampi(curStepCol, 0, 63);
			if (idx < (int) pts.size()) {
				params[ROW_SELECTOR_PARAM].setValue((float) pts[idx].row);
				params[poolParamId(1, 3)].setValue((float) pts[idx].col);
			} else {
				params[ROW_SELECTOR_PARAM].setValue(0.f);
				params[poolParamId(1, 3)].setValue(0.f);
				appendRow = 0; appendCol = 0;
			}
		} else if (curLayer < 13) {
			auto& evts = blocks[curBlock].drawEvts[curLayer - 11];
			int idx = flClampi(curStepCol, 0, 63);
			if (idx < (int) evts.size()) {
				params[ROW_SELECTOR_PARAM].setValue((float) evts[idx].row);
				params[poolParamId(1, 2)].setValue((float) evts[idx].step);
				params[poolParamId(0, 1)].setValue((float) evts[idx].dur);
			} else {
				params[ROW_SELECTOR_PARAM].setValue(0.f);
				params[poolParamId(1, 2)].setValue(0.f);
				params[poolParamId(0, 1)].setValue(1.f);
				appendRow = 0; appendStep = 0; appendDur = 1;
			}
		} else if (curLayer == 13) {
			int col = flClampi(curStepCol, 0, 15);
			params[ROW_SELECTOR_PARAM].setValue((float) blocks[curBlock].bounceEntry[col]);
		}
	}

	void snapshotPool() {
		for (int i = 0; i < 11; i++) lastPool[i] = params[poolIds[i]].getValue();
	}

	void storePool() {
		LayerSettings& ls = layerSet[curLayer];
		if (curSection == 1) {
			ls.loopSpeedIdx = flClampi((int) std::round(paramVal(poolParamId(1, 1))), 0, 3);
			ls.octave = flClampi((int) std::round(paramVal(poolParamId(1, 2))), -5, 5);
			if (curLayer < 7) {
				ls.loopStart = flClampi((int) std::round(paramVal(poolParamId(1, 3))), 0, 15) + 1;
				ls.loopEnd = flClampi((int) std::round(paramVal(poolParamId(0, 2))), 1, 16);
				if (ls.loopEnd < ls.loopStart) ls.loopEnd = ls.loopStart;
			}
			ls.gateMs = fracToGateMs(paramVal(poolParamId(0, 1)));
			ls.chokeGroup = flClampi((int) std::round(paramVal(poolParamId(0, 3))), 0, 3);
			ls.minOctave = flClampi((int) std::round(paramVal(poolParamId(0, 4))), -5, 5);
			ls.maxOctave = flClampi((int) std::round(paramVal(poolParamId(0, 5))), -5, 5);
			if (ls.maxOctave < ls.minOctave) ls.maxOctave = ls.minOctave;
			ls.octave = flClampi(ls.octave, ls.minOctave, ls.maxOctave);
			ls.outputMode = paramVal(EDITOR_SWITCH_1_PARAM) > 0.5f ? 1 : 0;
			return;
		}
		if (curLayer < 7) {
			blocks[curBlock].score[curLayer][flClampi(curStepCol, 0, 15)][flClampi(curRow, 0, 15)] =
				(int8_t) flClampi((int) std::round(paramVal(EDITOR_SWITCH_1_PARAM)), 0, 3);
		} else if (curLayer < 11) {
			auto& pts = blocks[curBlock].randomPts[curLayer - 7];
			int idx = flClampi((int) std::round(paramVal(STEP_COLUMN_SELECTOR_PARAM)), 0, 63);
			int row = flClampi((int) std::round(paramVal(ROW_SELECTOR_PARAM)), 0, 15);
			int col = flClampi((int) std::round(paramVal(poolParamId(1, 3))), 0, 15);
			if (idx < (int) pts.size()) {
				pts[idx].row = row; pts[idx].col = col;
			} else if (idx == (int) pts.size() && (int) pts.size() < 64) {
				if (appendRow != row || appendCol != col) {
					pts.push_back({row, col});
					appendRow = row; appendCol = col;
				}
			}
		} else if (curLayer < 13) {
			auto& evts = blocks[curBlock].drawEvts[curLayer - 11];
			int idx = flClampi((int) std::round(paramVal(STEP_COLUMN_SELECTOR_PARAM)), 0, 63);
			int row = flClampi((int) std::round(paramVal(ROW_SELECTOR_PARAM)), 0, 15);
			int step = flClampi((int) std::round(paramVal(poolParamId(1, 2))), 0, 15);
			int dur = flClampi((int) std::round(paramVal(poolParamId(0, 1))), 1, 16);
			if (idx < (int) evts.size()) {
				evts[idx] = {step, row, dur};
			} else if (idx == (int) evts.size() && (int) evts.size() < 64) {
				if (appendRow != row || appendStep != step || appendDur != dur) {
					evts.push_back({step, row, dur});
					appendRow = row; appendStep = step; appendDur = dur;
				}
			}
		} else if (curLayer == 13) {
			int col = flClampi((int) std::round(paramVal(STEP_COLUMN_SELECTOR_PARAM)), 0, 15);
			blocks[curBlock].bounceEntry[col] = flClampi((int) std::round(paramVal(ROW_SELECTOR_PARAM)), 0, 16);
		}
	}

	void syncEditor() {
		int b = flClampi((int) std::round(paramVal(BLOCK_SELECTOR_PARAM)), 0, 15);
		int l = flClampi((int) std::round(paramVal(LAYER_SELECTOR_PARAM)), 0, 15);
		int sec = flClampi((int) std::round(paramVal(SECTION_SELECTOR_PARAM)), 0, 1);
		int sc = flClampi((int) std::round(paramVal(STEP_COLUMN_SELECTOR_PARAM)), 0, 63);
		int rw = flClampi((int) std::round(paramVal(ROW_SELECTOR_PARAM)), 0, 16);
		if (b != lastBlock || l != lastLayer || sec != lastSection ||
		    (sec == 0 && lastLayer <= 13 && (sc != lastStepCol || rw != lastRow))) {
			// Store to previous context first (contexts captured in cur* members).
			storePool();
			curBlock = b; curLayer = l; curSection = sec; curStepCol = sc; curRow = rw;
			loadPool();
			snapshotPool();
		} else {
			curBlock = b; curLayer = l; curSection = sec;
			if (curLayer == 13) { curStepCol = sc; curRow = rw; }
			else if (curLayer < 13) { curStepCol = sc; curRow = rw; }
			storePool();
			snapshotPool();
			// Row/StepCol selector changes on Score/Bounce load the cell value.
			if (curSection == 0 && (curLayer < 7 || curLayer == 13) && (sc != lastStepCol || rw != lastRow))
				loadPool();
		}
		lastBlock = b; lastLayer = l; lastSection = sec;
		if (sec == 0 && l <= 13) { lastStepCol = sc; lastRow = rw; }
	}

	// ---- JSON persistence ----
	json_t* dataToJson() override {
		std::lock_guard<std::recursive_mutex> lock(dataMutex);
		syncEditor();
		json_t* rootJ = json_object();
		json_t* tempoJ = json_array();
		json_t* scoreJ = json_array();
		json_t* randJ = json_array();
		json_t* drawJ = json_array();
		json_t* bounceJ = json_array();
		for (int b = 0; b < 16; b++) {
			json_array_append_new(tempoJ, json_real(blocks[b].tempo));
			json_t* scoreB = json_array();
			for (int l = 0; l < 7; l++) {
				json_t* cells = json_array();
				for (int s = 0; s < 16; s++) for (int r = 0; r < 16; r++)
					if (blocks[b].score[l][s][r] > 0) {
						json_t* pair = json_array();
						json_array_append_new(pair, json_integer(s));
						json_array_append_new(pair, json_integer(r));
						json_array_append_new(pair, json_integer(blocks[b].score[l][s][r]));
						json_array_append_new(cells, pair);
					}
				json_array_append_new(scoreB, cells);
			}
			json_array_append_new(scoreJ, scoreB);
			json_t* randB = json_array();
			for (int l = 0; l < 4; l++) {
				json_t* pts = json_array();
				for (auto& pt : blocks[b].randomPts[l]) {
					json_t* pair = json_array();
					json_array_append_new(pair, json_integer(pt.row));
					json_array_append_new(pair, json_integer(pt.col));
					json_array_append_new(pts, pair);
				}
				json_array_append_new(randB, pts);
			}
			json_array_append_new(randJ, randB);
			json_t* drawB = json_array();
			for (int l = 0; l < 2; l++) {
				json_t* evts = json_array();
				for (auto& ev : blocks[b].drawEvts[l]) {
					json_t* trip = json_array();
					json_array_append_new(trip, json_integer(ev.step));
					json_array_append_new(trip, json_integer(ev.row));
					json_array_append_new(trip, json_integer(ev.dur));
					json_array_append_new(evts, trip);
				}
				json_array_append_new(drawB, evts);
			}
			json_array_append_new(drawJ, drawB);
			json_t* bnc = json_array();
			for (int c = 0; c < 16; c++) json_array_append_new(bnc, json_integer(blocks[b].bounceEntry[c]));
			json_array_append_new(bounceJ, bnc);
		}
		json_object_set_new(rootJ, "tempo", tempoJ);
		json_object_set_new(rootJ, "score", scoreJ);
		json_object_set_new(rootJ, "random", randJ);
		json_object_set_new(rootJ, "draw", drawJ);
		json_object_set_new(rootJ, "bounce", bounceJ);
		json_t* lsJ = json_array();
		for (int l = 0; l < 16; l++) {
			json_t* o = json_object();
			json_object_set_new(o, "gateMs", json_real(layerSet[l].gateMs));
			json_object_set_new(o, "loopSpeed", json_integer(layerSet[l].loopSpeedIdx));
			json_object_set_new(o, "octave", json_integer(layerSet[l].octave));
			json_object_set_new(o, "loopStart", json_integer(layerSet[l].loopStart));
			json_object_set_new(o, "loopEnd", json_integer(layerSet[l].loopEnd));
			json_object_set_new(o, "outputMode", json_integer(layerSet[l].outputMode));
			json_object_set_new(o, "chokeGroup", json_integer(layerSet[l].chokeGroup));
			json_object_set_new(o, "minOctave", json_integer(layerSet[l].minOctave));
			json_object_set_new(o, "maxOctave", json_integer(layerSet[l].maxOctave));
			json_array_append_new(lsJ, o);
		}
		json_object_set_new(rootJ, "layerSettings", lsJ);
		return rootJ;
	}

	void dataFromJson(json_t* rootJ) override {
		Module::dataFromJson(rootJ);
		std::lock_guard<std::recursive_mutex> lock(dataMutex);
		for (auto& b : blocks) b = BlockData();
		for (auto& ls : layerSet) ls = LayerSettings();
		for (int l = 0; l < 16; l++) if (l == 13) layerSet[l].loopSpeedIdx = 3;
		if (!rootJ) { resetLayerStates(); return; }
		auto numArr = [&](const char* key) -> json_t* {
			json_t* v = json_object_get(rootJ, key);
			return (v && json_is_array(v)) ? v : nullptr;
		};
		if (json_t* tempoJ = numArr("tempo"))
			for (int b = 0; b < 16 && b < (int) json_array_size(tempoJ); b++) {
				json_t* v = json_array_get(tempoJ, b);
				if (v && json_is_number(v)) blocks[b].tempo = flClampf((float) json_number_value(v), 40.f, 240.f);
			}
		if (json_t* scoreJ = numArr("score"))
			for (int b = 0; b < 16 && b < (int) json_array_size(scoreJ); b++) {
				json_t* scoreB = json_array_get(scoreJ, b);
				if (!scoreB || !json_is_array(scoreB)) continue;
				for (int l = 0; l < 7 && l < (int) json_array_size(scoreB); l++) {
					json_t* cells = json_array_get(scoreB, l);
					if (!cells || !json_is_array(cells)) continue;
					for (size_t k = 0; k < json_array_size(cells); k++) {
						json_t* pair = json_array_get(cells, k);
						if (!pair || !json_is_array(pair) || json_array_size(pair) < 2) continue;
						int s = flClampi((int) json_integer_value(json_array_get(pair, 0)), 0, 15);
						int r = flClampi((int) json_integer_value(json_array_get(pair, 1)), 0, 15);
						int lvl = json_array_size(pair) >= 3
							? flClampi((int) std::round(json_number_value(json_array_get(pair, 2))), 0, 3) : 1;
						blocks[b].score[l][s][r] = (int8_t) lvl;
					}
				}
			}
		if (json_t* randJ = numArr("random"))
			for (int b = 0; b < 16 && b < (int) json_array_size(randJ); b++) {
				json_t* randB = json_array_get(randJ, b);
				if (!randB || !json_is_array(randB)) continue;
				for (int l = 0; l < 4 && l < (int) json_array_size(randB); l++) {
					json_t* pts = json_array_get(randB, l);
					if (!pts || !json_is_array(pts)) continue;
					size_t n = std::min<size_t>(json_array_size(pts), 64);
					for (size_t k = 0; k < n; k++) {
						json_t* pair = json_array_get(pts, k);
						if (!pair || !json_is_array(pair) || json_array_size(pair) < 2) continue;
						RandPoint pt;
						pt.row = flClampi((int) json_integer_value(json_array_get(pair, 0)), 0, 15);
						pt.col = flClampi((int) json_integer_value(json_array_get(pair, 1)), 0, 15);
						blocks[b].randomPts[l].push_back(pt);
					}
				}
			}
		if (json_t* drawJ = numArr("draw"))
			for (int b = 0; b < 16 && b < (int) json_array_size(drawJ); b++) {
				json_t* drawB = json_array_get(drawJ, b);
				if (!drawB || !json_is_array(drawB)) continue;
				for (int l = 0; l < 2 && l < (int) json_array_size(drawB); l++) {
					json_t* evts = json_array_get(drawB, l);
					if (!evts || !json_is_array(evts)) continue;
					size_t n = std::min<size_t>(json_array_size(evts), 64);
					for (size_t k = 0; k < n; k++) {
						json_t* trip = json_array_get(evts, k);
						if (!trip || !json_is_array(trip) || json_array_size(trip) < 3) continue;
						DrawEvent ev;
						ev.step = flClampi((int) json_integer_value(json_array_get(trip, 0)), 0, 15);
						ev.row = flClampi((int) json_integer_value(json_array_get(trip, 1)), 0, 15);
						ev.dur = flClampi((int) json_integer_value(json_array_get(trip, 2)), 1, 16);
						blocks[b].drawEvts[l].push_back(ev);
					}
				}
			}
		if (json_t* bounceJ = numArr("bounce"))
			for (int b = 0; b < 16 && b < (int) json_array_size(bounceJ); b++) {
				json_t* bnc = json_array_get(bounceJ, b);
				if (!bnc || !json_is_array(bnc)) continue;
				for (int c = 0; c < 16 && c < (int) json_array_size(bnc); c++) {
					json_t* v = json_array_get(bnc, c);
					if (v && json_is_number(v)) blocks[b].bounceEntry[c] = flClampi((int) std::round(json_number_value(v)), 0, 16);
				}
			}
		if (json_t* lsJ = numArr("layerSettings"))
			for (int l = 0; l < 16 && l < (int) json_array_size(lsJ); l++) {
				json_t* o = json_array_get(lsJ, l);
				if (!o || !json_is_object(o)) continue;
				auto getF = [&](const char* key, float dflt) {
					json_t* v = json_object_get(o, key);
					return (v && json_is_number(v) && std::isfinite((float) json_number_value(v))) ? (float) json_number_value(v) : dflt;
				};
				layerSet[l].gateMs = flClampf(getF("gateMs", 100.f), 10.f, 9990.f);
				layerSet[l].loopSpeedIdx = flClampi((int) std::round(getF("loopSpeed", 2.f)), 0, 3);
				layerSet[l].octave = flClampi((int) std::round(getF("octave", 0.f)), -5, 5);
				layerSet[l].loopStart = flClampi((int) std::round(getF("loopStart", 1.f)), 1, 16);
				layerSet[l].loopEnd = flClampf(getF("loopEnd", 16.f), 1.f, 16.f) < (float) layerSet[l].loopStart
					? (float) layerSet[l].loopStart : flClampf(getF("loopEnd", 16.f), 1.f, 16.f);
				layerSet[l].outputMode = getF("outputMode", 0.f) > 0.5f ? 1 : 0;
				layerSet[l].chokeGroup = flClampi((int) std::round(getF("chokeGroup", 0.f)), 0, 3);
				layerSet[l].minOctave = flClampi((int) std::round(getF("minOctave", -5.f)), -5, 5);
				layerSet[l].maxOctave = flClampi((int) std::round(getF("maxOctave", 5.f)), -5, 5);
				if (layerSet[l].maxOctave < layerSet[l].minOctave) layerSet[l].maxOctave = layerSet[l].minOctave;
				layerSet[l].octave = flClampi(layerSet[l].octave, layerSet[l].minOctave, layerSet[l].maxOctave);
			}
		curBlock = flClampi((int) std::round(paramVal(BLOCK_SELECTOR_PARAM)), 0, 15);
		curLayer = flClampi((int) std::round(paramVal(LAYER_SELECTOR_PARAM)), 0, 15);
		curSection = flClampi((int) std::round(paramVal(SECTION_SELECTOR_PARAM)), 0, 1);
		curStepCol = flClampi((int) std::round(paramVal(STEP_COLUMN_SELECTOR_PARAM)), 0, 63);
		curRow = flClampi((int) std::round(paramVal(ROW_SELECTOR_PARAM)), 0, 16);
		lastBlock = lastLayer = lastSection = lastStepCol = lastRow = -1;
		loadPool();
		snapshotPool();
		resetLayerStates();
	}

	// ---- Editing actions (context menu, history-wrapped by widget) ----
	void copyBlockTo(int dst) {
		dst = flClampi(dst, 0, 15);
		if (dst == curBlock) return;
		blocks[dst] = blocks[curBlock];
	}
	void clearBlockData(int b) {
		b = flClampi(b, 0, 15);
		blocks[b] = BlockData();
		for (int c = 0; c < 16; c++) lstate[13].bouncePos[c] = 16;
	}
	void copyLayerToBlock(int dst) {
		dst = flClampi(dst, 0, 15);
		if (dst == curBlock) return;
		int l = curLayer;
		if (l < 7) std::memcpy(blocks[dst].score[l], blocks[curBlock].score[l], sizeof(blocks[dst].score[l]));
		else if (l < 11) blocks[dst].randomPts[l - 7] = blocks[curBlock].randomPts[l - 7];
		else if (l < 13) blocks[dst].drawEvts[l - 11] = blocks[curBlock].drawEvts[l - 11];
		else if (l == 13) std::memcpy(blocks[dst].bounceEntry, blocks[curBlock].bounceEntry, sizeof(blocks[dst].bounceEntry));
	}
	void clearLayerData(int b, int l) {
		b = flClampi(b, 0, 15); l = flClampi(l, 0, 15);
		if (l < 7) std::memset(blocks[b].score[l], 0, sizeof(blocks[b].score[l]));
		else if (l < 11) blocks[b].randomPts[l - 7].clear();
		else if (l < 13) blocks[b].drawEvts[l - 11].clear();
		else if (l == 13) std::memset(blocks[b].bounceEntry, 0, sizeof(blocks[b].bounceEntry));
	}
	void clearAllBlocks() {
		for (int b = 0; b < 16; b++) clearBlockData(b);
	}
	void resetAllBlocks() {
		clearAllBlocks();
		for (auto& ls : layerSet) ls = LayerSettings();
		layerSet[13].loopSpeedIdx = 3;
		blocks[curBlock].tempo = 75.f;
		resetLayerStates();
		loadPool();
		snapshotPool();
	}
	void rotateRandomShape(int quarterTurns) {
		if (curLayer < 7 || curLayer >= 11) return;
		auto& pts = blocks[curBlock].randomPts[curLayer - 7];
		for (auto& pt : pts) {
			int r = pt.row, c = pt.col;
			for (int q = 0; q < quarterTurns; q++) {
				int nr = c;
				int nc = 15 - r;
				r = nr; c = nc;
			}
			pt.row = flClampi(r, 0, 15);
			pt.col = flClampi(c, 0, 15);
		}
	}

	// ---- Drum kit templates (context menu, history-wrapped by widget) ----
	void loadDrumTemplate(int kind) {
		for (int l = 0; l < 4; l++)
			std::memset(blocks[curBlock].score[l], 0, sizeof(blocks[curBlock].score[l]));
		auto note = [&](int layer, int step, int row, int lvl) {
			blocks[curBlock].score[layer][flClampi(step, 0, 15)][flClampi(row, 0, 15)] = (int8_t) lvl;
		};
		for (int l = 0; l < 4; l++) {
			layerSet[l].outputMode = 1; // Drum
			layerSet[l].chokeGroup = (l >= 2) ? 1 : 0;
			params[MUTE_1_PARAM + l].setValue(0.f);
		}
		if (kind == 0) { // House Kit
			for (int s : {0, 4, 8, 12}) note(0, s, 0, 1);          // kick four-on-floor
			for (int s : {4, 12}) note(1, s, 4, 3);                 // snare beats, accented
			for (int s = 0; s < 16; s += 2) note(2, s, 8, 1);       // closed hats 8ths
			for (int s : {2, 6, 10, 14}) note(2, s, 8, 3);          // offbeat hat accents
			note(3, 14, 8, 1);                                      // open hat
		} else if (kind == 1) { // Breakbeat Kit
			for (int s : {0, 6, 10}) note(0, s, 0, 1);
			for (int s : {4, 12}) note(1, s, 4, 3);
			note(1, 14, 4, 2);                                      // ghost snare
			for (int s = 0; s < 16; s++) note(2, s, 8, 1);          // hats 16ths
			for (int s : {0, 4, 8, 12}) note(2, s, 8, 3);
			note(3, 6, 8, 1);
		} else { // Minimal Kit
			for (int s : {0, 8}) note(0, s, 0, 1);
			for (int s : {4, 12}) note(1, s, 4, 1);
			for (int s : {0, 4, 8, 12}) note(2, s, 8, 2);           // ghost hats on beats
			for (int s : {2, 6, 10, 14}) note(2, s, 8, 1);
			note(3, 6, 8, 1);
		}
		loadPool();
		snapshotPool();
	}

	// ---- Playback engine ----
	float layerStepSamples(int layer, double baseStepSec, float sr) {
		static const int vals[4] = {1, 2, 4, 8};
		int v = vals[flClampi(layerSet[layer].loopSpeedIdx, 0, 3)];
		return (float) (baseStepSec * (4.0 / (double) v) * sr);
	}
	int gateSamplesFor(int layer, float sr) {
		if (layerSet[layer].outputMode == 1)
			return std::max(1, (int) std::round(0.010f * sr)); // Drum mode: fixed 10 ms trigger
		return std::max(1, (int) std::round(layerSet[layer].gateMs / 1000.f * sr));
	}
	void applyChoke(int srcLayer) {
		int g = layerSet[srcLayer].chokeGroup;
		if (g <= 0) return;
		for (int m = 0; m < 16; m++) {
			if (m == srcLayer || layerSet[m].chokeGroup != g) continue;
			lstate[m].gateRemain = 0;
			for (auto& pn : polyNotes) if (pn.active && pn.layer == m) pn.active = false;
		}
	}
	void polyOnset(int layer, float pitchV, int gateSamples) {
		int slot = -1;
		for (int i = 0; i < 16; i++) if (!polyNotes[i].active) { slot = i; break; }
		if (slot < 0) {
			uint64_t best = UINT64_MAX;
			for (int i = 0; i < 16; i++) if (polyNotes[i].started < best) { best = polyNotes[i].started; slot = i; }
		}
		if (slot < 0) return;
		polyNotes[slot] = PolyNote();
		polyNotes[slot].active = true;
		polyNotes[slot].layer = layer;
		polyNotes[slot].pitch = pitchV;
		polyNotes[slot].remain = std::max(0, gateSamples);
		polyNotes[slot].started = ++allocCounter;
	}
	void layerOnset(int layer, float pitchV, int gateSamples, float accentVolts = 6.f) {
		LayerState& st = lstate[layer];
		if (st.gateRemain <= 0 || pitchV > st.pitchV) st.pitchV = pitchV;
		st.gateRemain = std::max(st.gateRemain, gateSamples);
		st.accentVolts = accentVolts;
		polyOnset(layer, pitchV, gateSamples);
		applyChoke(layer);
	}
	void setPositionText(int layer, int step) {
		(void)step;
		positionText = string::f("Block %d, selected layer %d %s", curBlock + 1, layer + 1, flModeName(layer));
	}
	int degreeFromPitchV(int layer, float volts) {
		volts = flSan(volts);
		int best = 0;
		float bestErr = 1e30f;
		for (int d = 0; d < 16; d++) {
			float err = std::fabs(rowVolts(layer, d) - volts);
			if (err < bestErr) { bestErr = err; best = d; }
		}
		return best;
	}

	void advanceLayer(int layer, float stepSamples, float sr) {
		LayerState& st = lstate[layer];
		int gateSamp = gateSamplesFor(layer, sr);
		if (layer < 7) {
			const LayerSettings& ls = layerSet[layer];
			if (st.stepPos < ls.loopStart - 1 || st.stepPos >= ls.loopEnd) st.stepPos = ls.loopStart - 1;
			int stepRead = flClampi(st.stepPos, 0, 15);
			float highest = 0.f;
			bool any = false;
			float bestAccentVolts = 0.f;
			for (int r = 0; r < 16; r++) {
				int lvl = blocks[curBlock].score[layer][stepRead][r];
				if (lvl <= 0) continue;
				float pv = rowVolts(layer, r);
				if (!any || pv > highest) highest = pv;
				any = true;
				polyOnset(layer, pv, gateSamp);
				float av = lvl == 3 ? 10.f : lvl == 2 ? 3.f : 6.f;
				if (av > bestAccentVolts) bestAccentVolts = av;
			}
			if (any) {
				st.pitchV = highest;
				st.gateRemain = std::max(st.gateRemain, gateSamp);
				st.accentVolts = bestAccentVolts;
				applyChoke(layer);
			}
			setPositionText(layer, stepRead);
			st.stepPos++;
		} else if (layer < 11) {
			auto& pts = blocks[curBlock].randomPts[layer - 7];
			if (pts.empty()) return;
			if (st.randDelay > 0) { st.randDelay--; return; }
			if (st.randIdx < 0 || st.randIdx >= (int) pts.size()) st.randIdx = 0;
			RandPoint& pt = pts[st.randIdx];
			float pv = rowVolts(layer, pt.row);
			layerOnset(layer, pv, gateSamp);
			setPositionText(layer, pt.col);
			int nextIdx = (st.randIdx + 1) % (int) pts.size();
			RandPoint& np = pts[nextIdx];
			int dist = std::abs(np.row - pt.row) + std::abs(np.col - pt.col);
			st.randDelay = std::max(0, dist - 1);
			st.randIdx = nextIdx;
		} else if (layer < 13) {
			auto& evts = blocks[curBlock].drawEvts[layer - 11];
			for (auto& ev : evts) {
				if (ev.step != st.stepPos) continue;
				float pv = rowVolts(layer, ev.row);
				int gs = std::max(1, (int) std::round((float) ev.dur * stepSamples));
				layerOnset(layer, pv, gs);
			}
			setPositionText(layer, st.stepPos);
			st.stepPos = (st.stepPos + 1) % 16;
		} else if (layer == 13) {
			for (int c = 0; c < 16; c++) {
				int entry = blocks[curBlock].bounceEntry[c];
				if (entry <= 1) continue;
				if (st.bouncePos[c] < 1 || st.bouncePos[c] > entry) { st.bouncePos[c] = entry; st.bounceDir[c] = -1; }
				st.bouncePos[c] += st.bounceDir[c];
				if (st.bouncePos[c] <= 1) {
					st.bouncePos[c] = 1;
					layerOnset(layer, rowVolts(layer, c), gateSamp);
					st.bounceDir[c] = 1;
					setPositionText(layer, c);
				} else if (st.bouncePos[c] >= entry) {
					st.bouncePos[c] = entry;
					st.bounceDir[c] = -1;
				}
			}
		}
		st.swingFlip ^= 1;
	}

	void updateDrawRecording(float sr) {
		(void) sr;
		for (int dl = 0; dl < 2; dl++) {
			int layer = 11 + dl;
			bool recOn = paramVal(dl == 0 ? DRAW1_RECORD_PARAM : DRAW2_RECORD_PARAM) > 0.5f;
			int pitchId = dl == 0 ? DRAW1_PITCH_INPUT : DRAW2_PITCH_INPUT;
			int gateId = dl == 0 ? DRAW1_GATE_INPUT : DRAW2_GATE_INPUT;
			LayerState& st = lstate[layer];
			bool gateHigh = inputs[gateId].isConnected() && inputs[gateId].getVoltage(0) >= 1.f;
			bool rise = gateHigh && !st.prevGateInput;
			bool fall = !gateHigh && st.prevGateInput;
			st.prevGateInput = gateHigh;
			if (!recOn) { st.recActive = false; continue; }
			if (rise && inputs[pitchId].isConnected()) {
				st.recActive = true;
				st.recStartStep = st.stepPos;
				st.recRow = degreeFromPitchV(layer, inputs[pitchId].getVoltage(0));
			} else if (fall && st.recActive) {
				int dur = st.stepPos - st.recStartStep;
				if (dur <= 0) dur += 16;
				dur = flClampi(dur, 1, 16);
				auto& evts = blocks[curBlock].drawEvts[dl];
				bool merged = false;
				for (auto& ev : evts) {
					if (ev.step == st.recStartStep && ev.row == st.recRow) { ev.dur = dur; merged = true; break; }
				}
				if (!merged) {
					if ((int) evts.size() >= 64) evts.erase(evts.begin());
					evts.push_back({st.recStartStep, st.recRow, dur});
				}
				st.recActive = false;
			}
		}
	}

	void updatePushSolo(float sr, double baseStepSec) {
		// Push (layer 15, index 14)
		{
			LayerState& st = lstate[14];
			bool pitchConn = inputs[PUSH_PITCH_INPUT].isConnected();
			bool gateConn = inputs[PUSH_GATE_INPUT].isConnected();
			float pitchV = pitchConn ? flSan(inputs[PUSH_PITCH_INPUT].getVoltage(0))
				: rowVolts(14, flClampi((int) std::round(paramVal(PUSH_PITCH_SELECTOR_PARAM)), 0, 15));
			bool active = gateConn ? (inputs[PUSH_GATE_INPUT].getVoltage(0) >= 1.f)
				: (pitchConn ? true : paramVal(PUSH_HOLD_PARAM) > 0.5f);
			if (active && !st.pushPrevActive) {
				if (st.pushLatched && std::fabs(pitchV - st.pushPitchV) < 0.01f) {
					st.pushLatched = false;
				} else {
					st.pushLatched = false;
					st.pushPitchV = pitchV;
				}
				st.holdSamples = 0;
			}
			static float prevPushHoldParam = 0.f;
			float holdParam = paramVal(PUSH_HOLD_PARAM);
			if (prevPushHoldParam > 0.5f && holdParam <= 0.5f && !gateConn)
				st.pushLatched = false;
			prevPushHoldParam = holdParam;
			if (active) {
				st.holdSamples++;
				st.pushPitchV = pitchV;
				if (st.holdSamples >= (long) std::round(0.5 * sr)) st.pushLatched = true;
			}
			bool sounding = active || st.pushLatched;
			if (sounding) {
				st.pitchV = st.pushPitchV;
				st.accentVolts = 6.f;
				st.gateRemain = 1;
				st.pushEvolve = std::min(10.f, st.pushEvolve + 10.f / (4.f * std::max(sr, 1.f)));
				bool found = false;
				for (auto& pn : polyNotes) {
					if (pn.active && pn.layer == 14) { pn.pitch = st.pushPitchV; pn.remain = 1; found = true; break; }
				}
				if (!found) polyOnset(14, st.pushPitchV, 1);
			} else {
				st.pushEvolve = std::max(0.f, st.pushEvolve - 10.f / (1.f * std::max(sr, 1.f)));
			}
			st.pushPrevActive = active;
		}
		// Solo (layer 16, index 15)
		{
			LayerState& st = lstate[15];
			bool pitchConn = inputs[SOLO_PITCH_INPUT].isConnected();
			bool gateConn = inputs[SOLO_GATE_INPUT].isConnected();
			float pitchV = pitchConn ? flSan(inputs[SOLO_PITCH_INPUT].getVoltage(0))
				: rowVolts(15, flClampi((int) std::round(paramVal(SOLO_PITCH_SELECTOR_PARAM)), 0, 15));
			bool active = gateConn ? (inputs[SOLO_GATE_INPUT].getVoltage(0) >= 1.f)
				: (pitchConn ? true : paramVal(SOLO_HOLD_PARAM) > 0.5f);
			static const float intervalSteps[15] = {0.125f, 0.25f, 0.5f, 1.f, 2.f, 3.f, 4.f, 6.f, 8.f, 12.f, 16.f, 24.f, 32.f, 48.f, 64.f};
			int ivIdx = flClampi((int) std::round(paramVal(SOLO_INTERVAL_SELECTOR_PARAM)), 0, 14);
			if (active) {
				if (st.soloTimer <= 0.f) {
					layerOnset(15, pitchV, gateSamplesFor(15, sr));
					float stepSamp = (float) (baseStepSec * (4.0 / (double) (1 << layerSet[15].loopSpeedIdx)) * sr);
					// loopSpeedIdx values map 1,2,4,8 via bit shift on idx: idx0->1,1->2,2->4,3->8
					st.soloTimer = std::max(1.f, intervalSteps[ivIdx] * stepSamp);
				}
				st.soloTimer -= 1.f;
			} else {
				st.soloTimer = 0.f;
			}
		}
	}

	void process(const ProcessArgs& args) override {
		std::lock_guard<std::recursive_mutex> lock(dataMutex);
		(void) paramVal(POSITION_STATUS_PARAM); // status-only display (quantity speaks positionText)
		float sr = args.sampleRate > 0.f ? args.sampleRate : 44100.f;
		syncEditor();

		// Block CV override (quantised 0-10V -> blocks 0-15)
		if (inputs[BLOCK_CV_INPUT].isConnected()) {
			float v = flSan(inputs[BLOCK_CV_INPUT].getVoltage(0));
			int cvBlock = flClampi((int) std::round(flClampf(v, 0.f, 10.f) / 10.f * 15.f), 0, 15);
			if (cvBlock != curBlock) {
				curBlock = cvBlock;
				resetLayerStates();
			}
		}
		blocks[curBlock].tempo = flClampf(paramVal(BPM_KNOB_PARAM), 40.f, 240.f);

		// Clock measurement (clock patched overrides internal BPM)
		bool clockConn = inputs[CLOCK_INPUT].isConnected();
		bool clockEdge = clockTrig.process(clockConn ? flSan(inputs[CLOCK_INPUT].getVoltage(0)) : 0.f);
		sinceClock += 1.0;
		if (clockEdge) {
			if (clockSeeded && sinceClock > 1.0)
				clockInterval = 0.7 * clockInterval + 0.3 * sinceClock;
			else if (!clockSeeded)
				clockSeeded = true;
			sinceClock = 0.0;
		}
		double baseStepSec = (clockConn && clockSeeded && clockInterval > 0.0)
			? clockInterval / sr
			: 60.0 / blocks[curBlock].tempo / 4.0;

		bool run = paramVal(RUN_SWITCH_PARAM) > 0.5f;
		timeSec += args.sampleTime;

		updateDrawRecording(sr);

		if (run) {
			for (int layer = 0; layer < 16; layer++) {
				if (paramVal(MUTE_1_PARAM + layer) > 0.5f) {
					lstate[layer].stepAcc = 0.f;
					lstate[layer].gateRemain = 0;
					for (auto& pn : polyNotes) if (pn.active && pn.layer == layer) pn.active = false;
					continue;
				}
				if (layer == 14 || layer == 15) continue; // Push/Solo handled per-sample below
				float stepSamp = layerStepSamples(layer, baseStepSec, sr);
				float swingS = flClampf(paramVal(SWING_KNOB_PARAM), 0.f, 75.f) / 100.f;
				if (swingS > 0.f)
					stepSamp *= (lstate[layer].swingFlip ? (1.f - swingS) : (1.f + swingS));
				lstate[layer].stepAcc += 1.f;
				while (lstate[layer].stepAcc >= stepSamp) {
					lstate[layer].stepAcc -= stepSamp;
					advanceLayer(layer, stepSamp, sr);
				}
			}
			updatePushSolo(sr, baseStepSec);
		}

		// Gate countdowns
		for (int layer = 0; layer < 16; layer++) {
			if (lstate[layer].gateRemain > 0) lstate[layer].gateRemain--;
		}
		for (auto& pn : polyNotes) {
			if (!pn.active) continue;
			if (pn.remain > 0) pn.remain--;
			if (pn.remain <= 0) pn.active = false;
		}

		// Outputs
		for (int layer = 0; layer < 16; layer++) {
			bool muted = paramVal(MUTE_1_PARAM + layer) > 0.5f;
			bool drumHold = layerSet[layer].outputMode == 1 && layer < 14;
			outputs[LAYER1_PITCH_OUTPUT + layer].setVoltage(flSan(drumHold ? rowVolts(layer, 0) : lstate[layer].pitchV));
			outputs[LAYER1_GATE_OUTPUT + layer].setVoltage((run && !muted && lstate[layer].gateRemain > 0) ? 10.f : 0.f);
			outputs[LAYER1_ACCENT_OUTPUT + layer].setVoltage((run && !muted && lstate[layer].gateRemain > 0)
				? flClampf(flSan(lstate[layer].accentVolts), 0.f, 10.f) : 0.f);
		}
		for (int i = 0; i < 16; i++) {
			outputs[POLY_PITCH_OUTPUT].setChannels(16);
			outputs[POLY_GATE_OUTPUT].setChannels(16);
			outputs[POLY_PITCH_OUTPUT].setVoltage(polyNotes[i].active ? flSan(polyNotes[i].pitch) : 0.f, i);
			outputs[POLY_GATE_OUTPUT].setVoltage((run && polyNotes[i].active && polyNotes[i].remain > 0) ? 10.f : 0.f, i);
		}
		outputs[PUSH_EVOLVE_OUTPUT].setVoltage(flClampf(lstate[14].pushEvolve, 0.f, 10.f));

		// SessionLights expander link (right side)
		{
			Module* exp = rightExpander.module;
			if (exp && exp->model && exp->model->slug == std::string("SessionLights")) {
				auto* inMsg = reinterpret_cast<const SessionLightsMsg*>(rightExpander.consumerMessage);
				if (inMsg && inMsg->magic == SL_MSG_MAGIC && inMsg->version == SL_MSG_VERSION && inMsg->hasBlockRequest) {
					int req = flClampi(inMsg->requestedBlock, 0, 15);
					if (req != curBlock) {
						curBlock = req;
						params[BLOCK_SELECTOR_PARAM].setValue((float) curBlock);
						resetLayerStates();
					}
				}
				auto* outMsg = reinterpret_cast<SessionLightsMsg*>(rightExpander.producerMessage);
				if (outMsg) {
					outMsg->magic = SL_MSG_MAGIC;
					outMsg->version = SL_MSG_VERSION;
					outMsg->clockPresent = true;
					outMsg->clockPulse = clockEdge;
					outMsg->running = run;
					outMsg->currentBlock = flClampi(curBlock, 0, 15);
					outMsg->hasBlockRequest = false;
					outMsg->requestedBlock = flClampi(curBlock, 0, 15);
				}
				rightExpander.messageFlipRequested = true;
			}
		}

		if (!run) {
			positionText = "Stopped";
		}
	}
};

static std::string flPoolDisplay(FutureLights* m, int field, float v) {
	if (!m || field == FL_NONE) return "Unused";
	switch (field) {
		case FL_GATE_MS: {
			float ms = FutureLights::fracToGateMs(v);
			return ms < 1000.f ? string::f("%.0f ms", (double) ms) : string::f("%.2f s", (double) (ms / 1000.f));
		}
		case FL_LOOPSPEED: {
			static const char* names[4] = {"Quarter", "Eighth", "Sixteenth", "Thirty-second"};
			return names[flClampi((int) std::round(v), 0, 3)];
		}
		case FL_OCTAVE: {
			int o = flClampi((int) std::round(v), -5, 5);
			if (o == 0) return "0 octaves";
			return string::f("%+d octave%s", o, std::abs(o) == 1 ? "" : "s");
		}
		case FL_LOOPSTART: return string::f("Loop start step %d", flClampi((int) std::round(v), 0, 15) + 1);
		case FL_LOOPEND: return string::f("Loop end step %d", flClampi((int) std::round(v), 1, 16));
		case FL_ROWDEG: return m->rowName(m->curLayer, flClampi((int) std::round(v), 0, 15));
		case FL_COL: return string::f("Column %d", flClampi((int) std::round(v), 0, 15) + 1);
		case FL_STEP: return string::f("Step %d", flClampi((int) std::round(v), 0, 15) + 1);
		case FL_DURATION: return string::f("%d steps", flClampi((int) std::round(v), 1, 16));
		case FL_POINTIDX: return string::f("Point %d", flClampi((int) std::round(v), 0, 63) + 1);
		case FL_EVENTIDX: return string::f("Event %d", flClampi((int) std::round(v), 0, 63) + 1);
		case FL_ENTRYCOL: return string::f("Column %d (%s)", flClampi((int) std::round(v), 0, 15) + 1,
			m->rowName(13, flClampi((int) std::round(v), 0, 15)).c_str());
		case FL_ENTRYROW: {
			int e = flClampi((int) std::round(v), 0, 16);
			return e == 0 ? "Off" : string::f("Entry row %d (%s)", e, m->rowName(13, e - 1).c_str());
		}
		case FL_CHOK: {
			int g = flClampi((int) std::round(v), 0, 3);
			return g == 0 ? "None" : string::f("Group %d", g);
		}
		case FL_MINOCT:
		case FL_MAXOCT: {
			int o = flClampi((int) std::round(v), -5, 5);
			if (o == 0) return "0 octaves";
			return string::f("%+d octave%s", o, std::abs(o) == 1 ? "" : "s");
		}
		case FL_OUTPUTMODE: return v > 0.5f ? "Drum" : "Pitch/Gate";
		case FL_NOTEVAL: {
			static const char* names[4] = {"Off", "On", "Ghost", "Accent"};
			return names[flClampi((int) std::round(v), 0, 3)];
		}
		default: return string::f("%.0f", (double) v);
	}
}

static std::string flPoolFieldLabel(int field, int kind, int slot) {
	switch (field) {
		case FL_GATE_MS: return "Gate length milliseconds";
		case FL_LOOPSPEED: return "Loop speed";
		case FL_OCTAVE: return "Octave";
		case FL_LOOPSTART: return "Loop start";
		case FL_LOOPEND: return "Loop end";
		case FL_OUTPUTMODE: return "Output mode";
		case FL_CHOK: return "Choke group";
		case FL_MINOCT: return "Minimum octave";
		case FL_MAXOCT: return "Maximum octave";
		case FL_NOTEVAL: return "Note length value";
		case FL_POINTIDX: return "Point index";
		case FL_ROWDEG: return "Row degree";
		case FL_COL: return "Column";
		case FL_EVENTIDX: return "Event index";
		case FL_STEP: return "Step";
		case FL_DURATION: return "Duration";
		case FL_ENTRYCOL: return "Entry column";
		case FL_ENTRYROW: return "Entry row";
		case FL_NOTEONOFF: return "Note on off";
		default: break;
	}
	if (kind == 1) return string::f("Editor selector %d (Unused)", slot);
	if (kind == 2) return "Editor switch (Unused)";
	return string::f("Editor control %d (Unused)", slot);
}
std::string FLPoolKnobQuantity::getLabel() {
	auto* m = dynamic_cast<FutureLights*>(module);
	if (!m) return string::f("Editor control %d", slot);
	int f = m->poolField(m->curLayer, m->curSection, 0, slot);
	return flPoolFieldLabel(f, 0, slot);
}
std::string FLPoolSelectQuantity::getLabel() {
	auto* m = dynamic_cast<FutureLights*>(module);
	if (!m) return string::f("Editor selector %d", slot);
	int f = m->poolField(m->curLayer, m->curSection, 1, slot);
	return flPoolFieldLabel(f, 1, slot);
}
std::string FLPoolSwitchQuantity::getLabel() {
	auto* m = dynamic_cast<FutureLights*>(module);
	if (!m) return "Editor switch";
	int f = m->poolField(m->curLayer, m->curSection, 2, 1);
	return flPoolFieldLabel(f, 2, 1);
}
std::string FLPoolKnobQuantity::getDisplayValueString() {
	auto* m = dynamic_cast<FutureLights*>(module);
	if (!m) return "Unused";
	int f = m->poolField(m->curLayer, m->curSection, 0, slot);
	if (f == FL_NONE) return "Unused";
	return flPoolDisplay(m, f, getValue());
}
std::string FLPoolSelectQuantity::getDisplayValueString() {
	auto* m = dynamic_cast<FutureLights*>(module);
	if (!m) return "Unused";
	int f = m->poolField(m->curLayer, m->curSection, 1, slot);
	if (f == FL_NONE) return "Unused";
	return flPoolDisplay(m, f, getValue());
}
void FLPoolSelectQuantity::setDisplayValueString(std::string s) {
	float v = 0.f;
	if (flParseFloat(s, &v)) setValue(flClampf(v, minValue, maxValue));
}
std::string FLPoolSwitchQuantity::getDisplayValueString() {
	auto* m = dynamic_cast<FutureLights*>(module);
	if (!m) return "Unused";
	int f = m->poolField(m->curLayer, m->curSection, 2, 1);
	if (f == FL_NONE) return "Unused";
	return flPoolDisplay(m, f, getValue());
}
void FLPoolSwitchQuantity::setDisplayValueString(std::string s) {
	float v = 0.f;
	if (flParseFloat(s, &v)) setValue(flClampf(v, minValue, maxValue));
}

std::string FLStepColQuantity::getDisplayValueString() {
	auto* m = dynamic_cast<FutureLights*>(module);
	if (!m) return "";
	int v = flClampi((int) std::round(flSan(getValue())), 0, 63);
	int l = m->curLayer;
	if (l < 7) return string::f("Step %d", v + 1);
	if (l < 11) return string::f("Point %d", v + 1);
	if (l < 13) return string::f("Event %d", v + 1);
	if (l == 13) return string::f("Column %d (%s)", v + 1, m->rowName(13, flClampi(v, 0, 15)).c_str());
	return "Unused";
}
std::string FLRowQuantity::getDisplayValueString() {
	auto* m = dynamic_cast<FutureLights*>(module);
	if (!m) return "";
	int v = (int) std::round(flSan(getValue()));
	if (paramId == FutureLights::PUSH_PITCH_SELECTOR_PARAM)
		return string::f("Push pitch %s", m->rowName(14, flClampi(v, 0, 15)).c_str());
	if (paramId == FutureLights::SOLO_PITCH_SELECTOR_PARAM)
		return string::f("Solo pitch %s", m->rowName(15, flClampi(v, 0, 15)).c_str());
	int l = m->curLayer;
	if (l == 13) {
		int e = flClampi(v, 0, 16);
		return e == 0 ? "Entry Off" : string::f("Entry row %d (%s)", e, m->rowName(13, e - 1).c_str());
	}
	if (l >= 14) return "Unused";
	int deg = flClampi(v, 0, 15);
	return string::f("Row %d: %s", deg + 1, m->rowName(l, deg).c_str());
}
std::string FLPositionQuantity::getDisplayValueString() {
	auto* m = dynamic_cast<FutureLights*>(module);
	if (!m) return "Stopped";
	std::lock_guard<std::recursive_mutex> lock(m->dataMutex);
	return m->positionText;
}

static void flWithHistory(FutureLights* m, std::function<void()> fn) {
	json_t* oldJ = m->toJson();
	fn();
	history::ModuleChange* h = new history::ModuleChange;
	h->name = "edit FutureLights";
	h->moduleId = m->id;
	h->oldModuleJ = oldJ;
	h->newModuleJ = m->toJson();
	APP->history->push(h);
}

struct FutureLightsWidget : ModuleWidget {
	FutureLightsWidget(FutureLights* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/FutureLights.svg")));
		addChild(createWidget<ScrewSilver>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewSilver>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewSilver>(Vec(RACK_GRID_WIDTH, box.size.y - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewSilver>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, box.size.y - RACK_GRID_WIDTH)));

		// Strip y=38
		addParam(createParamCentered<CKSS>(Vec(40.f, 38.f), module, FutureLights::RUN_SWITCH_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(95.f, 38.f), module, FutureLights::BPM_KNOB_PARAM));
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(160.f, 38.f), module, FutureLights::SCALE_SELECTOR_PARAM));
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(230.f, 38.f), module, FutureLights::TRANSPOSE_KNOB_PARAM));
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(300.f, 38.f), module, FutureLights::BLOCK_SELECTOR_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(360.f, 38.f), module, FutureLights::POSITION_STATUS_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(430.f, 38.f), module, FutureLights::SWING_KNOB_PARAM));

		// Editor selectors y=82
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(60.f, 82.f), module, FutureLights::LAYER_SELECTOR_PARAM));
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(140.f, 82.f), module, FutureLights::STEP_COLUMN_SELECTOR_PARAM));
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(220.f, 82.f), module, FutureLights::ROW_SELECTOR_PARAM));
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(320.f, 82.f), module, FutureLights::SECTION_SELECTOR_PARAM));

		// Push/Solo panel performance controls (right of editor row)
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(420.f, 82.f), module, FutureLights::PUSH_PITCH_SELECTOR_PARAM));
		addParam(createParamCentered<CKSS>(Vec(472.f, 82.f), module, FutureLights::PUSH_HOLD_PARAM));
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(524.f, 82.f), module, FutureLights::SOLO_PITCH_SELECTOR_PARAM));
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(576.f, 82.f), module, FutureLights::SOLO_INTERVAL_SELECTOR_PARAM));
		addParam(createParamCentered<CKSS>(Vec(628.f, 82.f), module, FutureLights::SOLO_HOLD_PARAM));

		// Pool band y=125
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(55.f, 125.f), module, FutureLights::EDITOR_SELECT_1_PARAM));
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(108.f, 125.f), module, FutureLights::EDITOR_SELECT_2_PARAM));
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(161.f, 125.f), module, FutureLights::EDITOR_SELECT_3_PARAM));
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(214.f, 125.f), module, FutureLights::EDITOR_SWITCH_1_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(267.f, 125.f), module, FutureLights::EDITOR_KNOB_1_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(320.f, 125.f), module, FutureLights::EDITOR_KNOB_2_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(373.f, 125.f), module, FutureLights::EDITOR_KNOB_3_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(426.f, 125.f), module, FutureLights::EDITOR_KNOB_4_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(479.f, 125.f), module, FutureLights::EDITOR_KNOB_5_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(532.f, 125.f), module, FutureLights::EDITOR_KNOB_6_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(585.f, 125.f), module, FutureLights::EDITOR_KNOB_7_PARAM));

		// Mute row y=168
		for (int i = 0; i < 16; i++)
			addParam(createParamCentered<CKSS>(Vec(35.f + (float) i * 40.f, 168.f), module, FutureLights::MUTE_1_PARAM + i));
		addParam(createParamCentered<CKSS>(Vec(685.f, 168.f), module, FutureLights::DRAW1_RECORD_PARAM));
		addParam(createParamCentered<CKSS>(Vec(650.f, 205.f), module, FutureLights::DRAW2_RECORD_PARAM));

		// Performance / clock inputs y=205
		addInput(createInputCentered<PJ301MPort>(Vec(60.f, 205.f), module, FutureLights::DRAW1_PITCH_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(95.f, 205.f), module, FutureLights::DRAW1_GATE_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(140.f, 205.f), module, FutureLights::DRAW2_PITCH_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(175.f, 205.f), module, FutureLights::DRAW2_GATE_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(230.f, 205.f), module, FutureLights::PUSH_PITCH_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(265.f, 205.f), module, FutureLights::PUSH_GATE_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(320.f, 205.f), module, FutureLights::SOLO_PITCH_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(355.f, 205.f), module, FutureLights::SOLO_GATE_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(430.f, 205.f), module, FutureLights::CLOCK_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(465.f, 205.f), module, FutureLights::BLOCK_CV_INPUT));

		// Layer accent outputs y=255
		for (int i = 0; i < 16; i++)
			addOutput(createOutputCentered<PJ301MPort>(Vec(30.f + (float) i * 34.f, 255.f), module, FutureLights::LAYER1_ACCENT_OUTPUT + i));

		// Layer pitch outputs y=285
		for (int i = 0; i < 16; i++)
			addOutput(createOutputCentered<PJ301MPort>(Vec(30.f + (float) i * 34.f, 285.f), module, FutureLights::LAYER1_PITCH_OUTPUT + i));
		addOutput(createOutputCentered<PJ301MPort>(Vec(600.f, 285.f), module, FutureLights::POLY_PITCH_OUTPUT));
		// Layer gate outputs y=330
		for (int i = 0; i < 16; i++)
			addOutput(createOutputCentered<PJ301MPort>(Vec(30.f + (float) i * 34.f, 330.f), module, FutureLights::LAYER1_GATE_OUTPUT + i));
		addOutput(createOutputCentered<PJ301MPort>(Vec(600.f, 330.f), module, FutureLights::POLY_GATE_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(645.f, 330.f), module, FutureLights::PUSH_EVOLVE_OUTPUT));
	}

		void onSelectKey(const SelectKeyEvent& e) override {
		if (warriorIsModuleMenuKey(e.key, e.mods, e.action)) {
			createContextMenu();
			e.consume(this);
			return;
		}
		ModuleWidget::onSelectKey(e);
	}
	void onHoverKey(const HoverKeyEvent& e) override {
		if (warriorIsModuleMenuKey(e.key, e.mods, e.action)) {
			createContextMenu();
			e.consume(this);
			return;
		}
		ModuleWidget::onHoverKey(e);
	}

void appendContextMenu(Menu* menu) override {
	try {
		auto* m = dynamic_cast<FutureLights*>(module);
		if (!m) return;
		menu->addChild(new MenuSeparator);
		menu->addChild(createSubmenuItem("Copy Block to...", "", [=](Menu* sub) {
			for (int dst = 0; dst < 16; dst++) {
				if (dst == m->curBlock) continue;
				sub->addChild(createMenuItem(string::f("Block %d", dst + 1), "", [=]() {
					flWithHistory(m, [=]() {
						std::lock_guard<std::recursive_mutex> l(m->dataMutex);
						m->copyBlockTo(dst);
					});
				}));
			}
		}));
		menu->addChild(createMenuItem("Clear Block", "", [=]() {
			flWithHistory(m, [=]() {
				std::lock_guard<std::recursive_mutex> l(m->dataMutex);
				m->clearBlockData(m->curBlock);
			});
		}));
		menu->addChild(createSubmenuItem("Copy Layer to Block...", "", [=](Menu* sub) {
			for (int dst = 0; dst < 16; dst++) {
				if (dst == m->curBlock) continue;
				sub->addChild(createMenuItem(string::f("Block %d", dst + 1), "", [=]() {
					flWithHistory(m, [=]() {
						std::lock_guard<std::recursive_mutex> l(m->dataMutex);
						m->copyLayerToBlock(dst);
					});
				}));
			}
		}));
		menu->addChild(createMenuItem("Clear Layer", "", [=]() {
			flWithHistory(m, [=]() {
				std::lock_guard<std::recursive_mutex> l(m->dataMutex);
				m->clearLayerData(m->curBlock, m->curLayer);
			});
		}));
		menu->addChild(createMenuItem("Clear All Blocks", "", [=]() {
			flWithHistory(m, [=]() {
				std::lock_guard<std::recursive_mutex> l(m->dataMutex);
				m->clearAllBlocks();
			});
		}));
		menu->addChild(createMenuItem("Reset All Blocks", "", [=]() {
			flWithHistory(m, [=]() {
				std::lock_guard<std::recursive_mutex> l(m->dataMutex);
				m->resetAllBlocks();
			});
		}));
		menu->addChild(createSubmenuItem("Load Drum Kit Template", "", [=](Menu* sub) {
			sub->addChild(createMenuItem("House Kit", "", [=]() {
				flWithHistory(m, [=]() {
					std::lock_guard<std::recursive_mutex> l(m->dataMutex);
					m->loadDrumTemplate(0);
				});
			}));
			sub->addChild(createMenuItem("Breakbeat Kit", "", [=]() {
				flWithHistory(m, [=]() {
					std::lock_guard<std::recursive_mutex> l(m->dataMutex);
					m->loadDrumTemplate(1);
				});
			}));
			sub->addChild(createMenuItem("Minimal Kit", "", [=]() {
				flWithHistory(m, [=]() {
					std::lock_guard<std::recursive_mutex> l(m->dataMutex);
					m->loadDrumTemplate(2);
				});
			}));
		}));
		if (m->curLayer >= 7 && m->curLayer < 11) {
			menu->addChild(createSubmenuItem("Rotate Shape", "", [=](Menu* sub) {
				sub->addChild(createMenuItem("Rotate 90 degrees", "", [=]() {
					flWithHistory(m, [=]() {
						std::lock_guard<std::recursive_mutex> l(m->dataMutex);
						m->rotateRandomShape(1);
					});
				}));
				sub->addChild(createMenuItem("Rotate 180 degrees", "", [=]() {
					flWithHistory(m, [=]() {
						std::lock_guard<std::recursive_mutex> l(m->dataMutex);
						m->rotateRandomShape(2);
					});
				}));
				sub->addChild(createMenuItem("Rotate 270 degrees", "", [=]() {
					flWithHistory(m, [=]() {
						std::lock_guard<std::recursive_mutex> l(m->dataMutex);
						m->rotateRandomShape(3);
					});
				}));
			}));
		}
		} catch (...) {
		// Never throw into Rack menu building (RackAccess catches exceptions).
	}
}
};

Model* modelFutureLights = createModel<FutureLights, FutureLightsWidget>("FutureLights");
