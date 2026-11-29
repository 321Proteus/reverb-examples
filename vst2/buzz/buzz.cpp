/**
 * @file buzz.cpp
 * @brief Buzz: last-note-priority mono synth, PolyBLEP saw/pulse, AR envelope.
 */
#include "buzz.h"

namespace rvx::buzz {

namespace {

const char* const labels[num_params] = { "PULSE", "RELEASE", "LEVEL" };
const float defaults[num_params] = { 0.5f, 0.3f, 0.7f };

constexpr std::uint32_t chunk_magic = 0x7A427652u; // 'RvBz'
constexpr std::uint32_t chunk_version = 1;

/** @brief Release 0..1 to seconds (5 ms..2 s, exponential). */
float release_s(float v) { return 0.005f * std::pow(400.f, v); }
/** @brief Level 0..1 to dB (-40..0). */
float level_db(float v) { return -40.f + 40.f * v; }
/** @brief Pulse 0..1 to pulse width; below 0.5 the shape blends saw into
 * square. */
float pulse_width(float v) {
	return v < 0.5f ? 0.5f : 0.5f - 0.45f * (v - 0.5f) * 2.f;
}
float saw_mix(float v) { return v < 0.5f ? 1.f - 2.f * v : 0.f; }

/** @brief Two-sample polynomial band-limited step residual. */
inline float poly_blep(float t, float dt) {
	if (t < dt) {
		t /= dt;
		return t + t - t * t - 1.f;
	}
	if (t > 1.f - dt) {
		t = (t - 1.f) / dt;
		return t * t + t + t + 1.f;
	}
	return 0.f;
}

/** @brief Value without unit. */
void format_number(int index, float v, char* out, std::size_t size) {
	switch (index) {
	case p_pulse:
		if (v < 0.5f) std::snprintf(out, size, "saw%.0f", saw_mix(v) * 100.f);
		else
			std::snprintf(out, size, "pw%.0f", pulse_width(v) * 100.f);
		break;
	case p_release:
		std::snprintf(out, size, "%.0f", release_s(v) * 1000.f);
		break;
	case p_level: std::snprintf(out, size, "%.1f", level_db(v)); break;
	default:	  out[0] = 0; break;
	}
}

} // namespace

/** @brief Creates the synth, its parameters and the editor. */
buzz_t::buzz_t(audioMasterCallback master)
	: AudioEffectX(master, 1, num_params), bridge_(nullptr), num_events_(0),
	  num_held_(0), velocity_(0.f), phase_(0.f), freq_(440.f) {
	for (int i = 0; i < num_params; i++)
		params_[i].store(defaults[i]);
	setNumInputs(0);
	setNumOutputs(2);
	setUniqueID(CCONST('R', 'v', 'B', 'z'));
	isSynth();
	canProcessReplacing();
	canDoubleReplacing();
	programsAreChunks();
	setSampleRate(44100.f);

	rvx::ui::editor_desc_t desc = { "BUZZ", "VST2 INSTRUMENT",
		rvx::ui::theme_amber, num_params, labels, defaults };
	bridge_ = new rvx::vst2::editor_bridge_t(this, this, desc);
	setEditor(bridge_);
}

/** @brief Stores a normalized value and mirrors it to the editor. */
void buzz_t::setParameter(VstInt32 index, float value) {
	if (index < 0 || index >= num_params) return;
	value = rvx::dsp::clamp(value, 0.f, 1.f);
	params_[index].store(value);
	if (bridge_) bridge_->sync(index, value);
}

float buzz_t::getParameter(VstInt32 index) {
	return index >= 0 && index < num_params ? params_[index].load() : 0.f;
}

void buzz_t::getParameterName(VstInt32 index, char* text) {
	static const char* const names[num_params] = { "Pulse", "Release",
		"Level" };
	rvx::vst2::copy_string(text,
		index >= 0 && index < num_params ? names[index] : "",
		kVstMaxParamStrLen - 1);
}

void buzz_t::getParameterLabel(VstInt32 index, char* label) {
	static const char* const units[num_params] = { "%", "ms", "dB" };
	rvx::vst2::copy_string(label,
		index >= 0 && index < num_params ? units[index] : "",
		kVstMaxParamStrLen - 1);
}

void buzz_t::getParameterDisplay(VstInt32 index, char* text) {
	char buf[32];
	format_number(index, getParameter(index), buf, sizeof(buf));
	rvx::vst2::copy_string(text, buf, kVstMaxParamStrLen - 1);
}

/** @brief Value text for the editor, with unit. */
void buzz_t::format_param(int index, float v, char* out, std::size_t size) {
	char buf[32];
	format_number(index, v, buf, sizeof(buf));
	std::snprintf(out, size, "%s%s", buf,
		index == p_pulse ? "%" : (index == p_release ? " ms" : " dB"));
}

/** @brief Serializes the parameters into a small versioned struct. */
VstInt32 buzz_t::getChunk(void** data, bool) {
	chunk_.magic = chunk_magic;
	chunk_.version = chunk_version;
	for (int i = 0; i < num_params; i++)
		chunk_.params[i] = params_[i].load();
	*data = &chunk_;
	return (VstInt32)sizeof(chunk_);
}

/** @brief Restores parameters from a chunk produced by getChunk. */
VstInt32 buzz_t::setChunk(void* data, VstInt32 size, bool) {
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

void buzz_t::getProgramName(char* name) {
	rvx::vst2::copy_string(name, "Default", kVstMaxProgNameLen - 1);
}

/** @brief Re-times smoothers and the envelope for the new rate. */
void buzz_t::setSampleRate(float rate) {
	AudioEffectX::setSampleRate(rate);
	pulse_.reset(rate, params_[p_pulse].load());
	level_.reset(rate, params_[p_level].load());
	env_.set(rate, 0.002f, release_s(params_[p_release].load()));
}

/** @brief Silences the voice when the plugin is switched on. */
void buzz_t::resume() {
	AudioEffectX::resume();
	num_held_ = 0;
	num_events_.store(0);
	env_ = rvx::dsp::ar_env_t();
	setSampleRate(getSampleRate());
}

/** @brief Queues note on/off (and all-notes-off) events for the next block. */
VstInt32 buzz_t::processEvents(VstEvents* events) {
	int n = num_events_.load();
	for (VstInt32 i = 0; i < events->numEvents && n < max_events; i++) {
		VstEvent* ev = events->events[i];
		if (ev->type != kVstMidiType) continue;
		const VstMidiEvent* m = (const VstMidiEvent*)ev;
		int status = (unsigned char)m->midiData[0] & 0xF0;
		int d1 = (unsigned char)m->midiData[1] & 0x7F;
		int d2 = (unsigned char)m->midiData[2] & 0x7F;
		note_event_t e = { m->deltaFrames < 0 ? 0 : (int)m->deltaFrames, d1,
			0 };
		if (status == 0x90) e.velocity = d2;
		else if (status == 0x80)
			e.velocity = 0;
		else if (status == 0xB0 && (d1 == 123 || d1 == 120))
			e.note = -1;
		else
			continue;
		events_[n++] = e;
	}
	num_events_.store(n);
	return 1;
}

/** @brief Points the oscillator at the newest held note (legato). */
void buzz_t::retarget() {
	if (num_held_ == 0) {
		env_.gate_off();
		return;
	}
	freq_ = rvx::dsp::note_to_hz((float)held_[num_held_ - 1]);
}

/** @brief Applies one note event with last-note priority. */
void buzz_t::handle(const note_event_t& e) {
	if (e.note < 0) {
		num_held_ = 0;
		retarget();
		return;
	}
	int w = 0;
	for (int i = 0; i < num_held_; i++)
		if (held_[i] != e.note) held_[w++] = held_[i];
	num_held_ = w;
	if (e.velocity > 0) {
		if (num_held_ == max_held) {
			for (int i = 1; i < max_held; i++)
				held_[i - 1] = held_[i];
			num_held_--;
		}
		bool was_idle = !env_.active() || num_held_ == 0;
		held_[num_held_++] = e.note;
		velocity_ = 0.25f + 0.75f * (float)e.velocity / 127.f;
		retarget();
		if (was_idle) phase_ = 0.f;
		env_.gate_on();
	} else {
		retarget();
	}
}

/** @brief Renders one band-limited oscillator sample. */
float buzz_t::render() {
	float sr = getSampleRate();
	float dt = freq_ / sr;
	if (dt > 0.45f) dt = 0.45f;
	float p = pulse_.next();
	float width = pulse_width(p), mix = saw_mix(p);
	float t = phase_;
	float saw = 2.f * t - 1.f - poly_blep(t, dt);
	float t2 = t - width + (t < width ? 1.f : 0.f);
	float pulse = (t < width ? 1.f : -1.f) + poly_blep(t, dt) -
				  poly_blep(t2, dt) - (2.f * width - 1.f);
	phase_ += dt;
	if (phase_ >= 1.f) phase_ -= 1.f;
	return mix * saw + (1.f - mix) * pulse;
}

/** @brief Shared 32/64-bit processing with sample-accurate events. */
template <class T> void buzz_t::process(T** out, VstInt32 frames) {
	pulse_.target = params_[p_pulse].load();
	level_.target = params_[p_level].load();
	env_.set(getSampleRate(), 0.002f, release_s(params_[p_release].load()));
	int count = num_events_.load();
	int next = 0;
	for (VstInt32 n = 0; n < frames; n++) {
		while (next < count && events_[next].frame <= n)
			handle(events_[next++]);
		float s = 0.f;
		if (env_.active()) {
			float e = env_.next();
			s = render() * e * velocity_ * 0.5f *
				rvx::dsp::db_to_gain(level_db(level_.next()));
		}
		out[0][n] = (T)s;
		out[1][n] = (T)s;
	}
	while (next < count)
		handle(events_[next++]);
	num_events_.store(0);
}

bool buzz_t::getEffectName(char* name) {
	rvx::vst2::copy_string(name, "Buzz", kVstMaxEffectNameLen - 1);
	return true;
}

bool buzz_t::getVendorString(char* text) {
	rvx::vst2::copy_string(text, "REverb Examples", kVstMaxVendorStrLen - 1);
	return true;
}

bool buzz_t::getProductString(char* text) {
	rvx::vst2::copy_string(
		text, "REverb Examples VST2", kVstMaxProductStrLen - 1);
	return true;
}

VstInt32 buzz_t::getVendorVersion() { return 1000; }

VstInt32 buzz_t::canDo(char* text) {
	if (!std::strcmp(text, "receiveVstEvents")) return 1;
	if (!std::strcmp(text, "receiveVstMidiEvent")) return 1;
	return 0;
}

VstPlugCategory buzz_t::getPlugCategory() { return kPlugCategSynth; }

void buzz_t::processReplacing(float**, float** out, VstInt32 frames) {
	process(out, frames);
}

void buzz_t::processDoubleReplacing(double**, double** out, VstInt32 frames) {
	process(out, frames);
}

} // namespace rvx::buzz

/** @brief Plugin factory called from VSTPluginMain. */
AudioEffect* createEffectInstance(audioMasterCallback master) {
	return new rvx::buzz::buzz_t(master);
}
