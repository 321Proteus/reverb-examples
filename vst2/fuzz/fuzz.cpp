/**
 * @file fuzz.cpp
 * @brief Fuzz: pre-gain into an asymmetric tanh shaper, then a one-pole
 * low-pass.
 */
#include "fuzz.h"

RVX_DECLARE_EDITOR_SPEC(fuzz);

namespace rvx::fuzz {

namespace {

const float defaults[num_params] = { 0.5f, 0.6f, 0.7f, 1.f };

constexpr std::uint32_t chunk_magic = 0x7A467652u; // 'RvFz'
constexpr std::uint32_t chunk_version = 2;
constexpr float bias = 0.25f; // asymmetry: even harmonics

/** @brief Flushes tiny values so the filter state never goes denormal. */
inline float flush(float x) { return std::fabs(x) < 1e-15f ? 0.f : x; }

} // namespace

/** @brief Creates the effect, its parameters and the editor. */
fuzz_t::fuzz_t(audioMasterCallback master)
	: AudioEffectX(master, 1, num_params), bridge_(nullptr) {
	for (int i = 0; i < num_params; i++)
		params_[i].store(defaults[i]);
	lp_[0] = lp_[1] = 0.f;
	setNumInputs(2);
	setNumOutputs(2);
	setUniqueID(CCONST('R', 'v', 'F', 'z'));
	canProcessReplacing();
	canDoubleReplacing();
	programsAreChunks();
	setSampleRate(44100.f);

	bridge_ = new rvx::vst2::editor_bridge_t(this, rvx_editor_spec_fuzz());
	setEditor(bridge_);
}

/** @brief Stores a normalized value and mirrors it to the editor. */
void fuzz_t::setParameter(VstInt32 index, float value) {
	if (index < 0 || index >= num_params) return;
	value = rvx::dsp::clamp(value, 0.f, 1.f);
	params_[index].store(value);
	if (bridge_) bridge_->sync(index, value);
}

float fuzz_t::getParameter(VstInt32 index) {
	return index >= 0 && index < num_params ? params_[index].load() : 0.f;
}

void fuzz_t::getParameterName(VstInt32 index, char* text) {
	static const char* const names[num_params] = { "Drive", "Tone", "Level",
		"Active" };
	rvx::vst2::copy_string(text,
		index >= 0 && index < num_params ? names[index] : "",
		kVstMaxParamStrLen - 1);
}

/** @brief Unit of the current value, from the editor's format text. */
void fuzz_t::getParameterLabel(VstInt32 index, char* label) {
	char display[kVstMaxParamStrLen];
	rvx::vst2::param_texts(
		rvx_editor_spec_fuzz(), index, getParameter(index), display, label);
}

/** @brief Value text from the editor's format function. */
void fuzz_t::getParameterDisplay(VstInt32 index, char* text) {
	char label[kVstMaxParamStrLen];
	rvx::vst2::param_texts(
		rvx_editor_spec_fuzz(), index, getParameter(index), text, label);
}

/** @brief Serializes the parameters into a small versioned struct. */
VstInt32 fuzz_t::getChunk(void** data, bool) {
	chunk_.magic = chunk_magic;
	chunk_.version = chunk_version;
	for (int i = 0; i < num_params; i++)
		chunk_.params[i] = params_[i].load();
	*data = &chunk_;
	return (VstInt32)sizeof(chunk_);
}

/** @brief Restores parameters from a chunk produced by getChunk. */
VstInt32 fuzz_t::setChunk(void* data, VstInt32 size, bool) {
	if (!data || size < (VstInt32)sizeof(chunk_t)) return 0;
	chunk_t c;
	std::memcpy(&c, data, sizeof(c));
	if (c.magic != chunk_magic || c.version != chunk_version) return 0;
	for (int i = 0; i < num_params; i++) {
		float v = c.params[i];
		setParameter(i, std::isfinite(v) ? v : defaults[i]);
	}
	return 1;
}

void fuzz_t::getProgramName(char* name) {
	rvx::vst2::copy_string(name, "Default", kVstMaxProgNameLen - 1);
}

/** @brief Re-times the smoothers for the new rate. */
void fuzz_t::setSampleRate(float rate) {
	AudioEffectX::setSampleRate(rate);
	drive_.reset(rate, params_[p_drive].load());
	tone_.reset(rate, params_[p_tone].load());
	level_.reset(rate, params_[p_level].load());
	active_.reset(rate, params_[p_active].load() > 0.5f ? 1.f : 0.f, 15.f);
}

/** @brief Clears filter state when the plugin is switched on. */
void fuzz_t::resume() {
	AudioEffectX::resume();
	lp_[0] = lp_[1] = 0.f;
	setSampleRate(getSampleRate());
}

bool fuzz_t::getEffectName(char* name) {
	rvx::vst2::copy_string(name, "Fuzz", kVstMaxEffectNameLen - 1);
	return true;
}

bool fuzz_t::getVendorString(char* text) {
	rvx::vst2::copy_string(text, "REverb Examples", kVstMaxVendorStrLen - 1);
	return true;
}

bool fuzz_t::getProductString(char* text) {
	rvx::vst2::copy_string(
		text, "REverb Examples VST2", kVstMaxProductStrLen - 1);
	return true;
}

VstInt32 fuzz_t::getVendorVersion() { return 1000; }

VstInt32 fuzz_t::canDo(char* text) {
	if (!std::strcmp(text, "plugAsChannelInsert")) return 1;
	if (!std::strcmp(text, "plugAsSend")) return 1;
	return 0;
}

VstPlugCategory fuzz_t::getPlugCategory() { return kPlugCategEffect; }

/** @brief Shared 32/64-bit processing. */
template <class T> void fuzz_t::process(T** in, T** out, VstInt32 frames) {
	drive_.target = params_[p_drive].load();
	tone_.target = params_[p_tone].load();
	level_.target = params_[p_level].load();
	active_.target = params_[p_active].load() > 0.5f ? 1.f : 0.f;
	const float sr = getSampleRate();
	const float tb = std::tanh(bias);
	for (VstInt32 n = 0; n < frames; n++) {
		float gain = rvx::dsp::db_to_gain(drive_db(drive_.next()));
		float fc = tone_hz(tone_.next());
		float a = 1.f - std::exp(-2.f * rvx::dsp::pi * fc / sr);
		float lvl = rvx::dsp::db_to_gain(level_db(level_.next()));
		float act = active_.next();
		if (act < 1e-4f && active_.target == 0.f) {
			lp_[0] = lp_[1] = 0.f; // settled bypass: clean pass-through
			for (int c = 0; c < 2; c++)
				out[c][n] = in[c][n];
			continue;
		}
		for (int c = 0; c < 2; c++) {
			float x = (float)in[c][n];
			float y = std::tanh(x * gain + bias) - tb;
			lp_[c] = flush(lp_[c] + a * (y - lp_[c]));
			out[c][n] = (T)(x + (lp_[c] * lvl - x) * act);
		}
	}
}

void fuzz_t::processReplacing(float** in, float** out, VstInt32 frames) {
	process(in, out, frames);
}

void fuzz_t::processDoubleReplacing(
	double** in, double** out, VstInt32 frames) {
	process(in, out, frames);
}

} // namespace rvx::fuzz

/** @brief Plugin factory called from VSTPluginMain. */
AudioEffect* createEffectInstance(audioMasterCallback master) {
	return new rvx::fuzz::fuzz_t(master);
}
