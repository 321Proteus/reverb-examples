/**
 * @file buzz.cpp
 * @brief Buzz: 8-voice noise instrument. Noise (white / pink / brown) into a
 * TPT state-variable filter (LP / BP / HP) with keyboard tracking, shaped by
 * a short-attack AR envelope.
 */
#include "buzz.h"

RVX_DECLARE_EDITOR_SPEC(buzz);

namespace rvx::buzz {

namespace {

const float defaults[num_params] = { 0.5f, 0.f, 0.5f, 0.35f, 0.5f, 0.35f };

constexpr std::uint32_t chunk_magic = 0x7A427652u; // 'RvBz'
constexpr std::uint32_t chunk_version = 2;
constexpr float attack_s = 0.005f;
constexpr float voice_gain = 0.3f;

/** @brief Flushes tiny values so filter state never goes denormal. */
inline float flush(float x) { return std::fabs(x) < 1e-15f ? 0.f : x; }

/** @brief Clears a voice's generator and filter memory. */
void clear_state(voice_t& v) {
	for (float& b : v.pink)
		b = 0.f;
	v.brown = 0.f;
	v.ic1 = v.ic2 = 0.f;
}

} // namespace

/** @brief Creates the synth, its parameters and the editor. */
buzz_t::buzz_t(audioMasterCallback master)
	: AudioEffectX(master, 1, num_params), bridge_(nullptr), num_events_(0),
	  clock_(0) {
	for (int i = 0; i < num_params; i++)
		params_[i].store(defaults[i]);
	for (int i = 0; i < num_voices; i++)
		voices_[i].rng.state = 0x9E3779B9u + 0x632BE5ABu * (std::uint32_t)i;
	setNumInputs(0);
	setNumOutputs(2);
	setUniqueID(CCONST('R', 'v', 'B', 'z'));
	isSynth();
	canProcessReplacing();
	canDoubleReplacing();
	programsAreChunks();
	setSampleRate(44100.f);

	bridge_ = new rvx::vst2::editor_bridge_t(this, rvx_editor_spec_buzz());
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
	static const char* const names[num_params] = { "Noise", "Filter", "Cutoff",
		"Res", "Track", "Release" };
	rvx::vst2::copy_string(text,
		index >= 0 && index < num_params ? names[index] : "",
		kVstMaxParamStrLen - 1);
}

/** @brief Unit of the current value, from the editor's format text. */
void buzz_t::getParameterLabel(VstInt32 index, char* label) {
	char display[kVstMaxParamStrLen];
	rvx::vst2::param_texts(
		rvx_editor_spec_buzz(), index, getParameter(index), display, label);
}

/** @brief Value text (option names for discrete parameters). */
void buzz_t::getParameterDisplay(VstInt32 index, char* text) {
	char label[kVstMaxParamStrLen];
	rvx::vst2::param_texts(
		rvx_editor_spec_buzz(), index, getParameter(index), text, label);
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

/** @brief Re-times the smoothers for the new rate. */
void buzz_t::setSampleRate(float rate) {
	AudioEffectX::setSampleRate(rate);
	cutoff_.reset(rate, params_[p_cutoff].load());
	res_.reset(rate, params_[p_res].load());
	track_.reset(rate, params_[p_track].load());
}

/** @brief Silences all voices when the plugin is switched on. */
void buzz_t::resume() {
	AudioEffectX::resume();
	num_events_.store(0);
	silence();
	setSampleRate(getSampleRate());
}

/** @brief Hard-stops every voice. */
void buzz_t::silence() {
	for (voice_t& v : voices_) {
		v.gate = false;
		v.note = -1;
		v.env = rvx::dsp::ar_env_t();
		clear_state(v);
	}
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

/** @brief Starts a voice: a free one, else the oldest. */
void buzz_t::note_on(int note, int velocity) {
	voice_t* pick = nullptr;
	for (voice_t& v : voices_)
		if (!v.env.active()) {
			pick = &v;
			break;
		}
	if (!pick) {
		pick = &voices_[0];
		for (voice_t& v : voices_)
			if (v.age < pick->age) pick = &v;
	}
	pick->note = note;
	pick->gate = true;
	pick->velocity = (float)velocity / 127.f;
	pick->age = ++clock_;
	if (!pick->env.active()) clear_state(*pick);
	pick->env.gate_on();
}

/** @brief Releases every gated voice playing @p note. */
void buzz_t::note_off(int note) {
	for (voice_t& v : voices_)
		if (v.gate && v.note == note) {
			v.gate = false;
			v.env.gate_off();
		}
}

/** @brief Applies one note event. */
void buzz_t::handle(const note_event_t& e) {
	if (e.note < 0) {
		for (voice_t& v : voices_) {
			v.gate = false;
			v.env.gate_off();
		}
	} else if (e.velocity > 0) {
		note_on(e.note, e.velocity);
	} else {
		note_off(e.note);
	}
}

/**
 * @brief One noise sample of the given colour, level-matched (white is
 * uniform in [-1, 1); pink is Paul Kellet's filter, brown a leaky integral).
 */
float buzz_t::noise_sample(voice_t& v, int kind) {
	float w = v.rng.next();
	if (kind == noise_white) return w;
	if (kind == noise_pink) {
		float* b = v.pink;
		b[0] = 0.99886f * b[0] + w * 0.0555179f;
		b[1] = 0.99332f * b[1] + w * 0.0750759f;
		b[2] = 0.96900f * b[2] + w * 0.1538520f;
		b[3] = 0.86650f * b[3] + w * 0.3104856f;
		b[4] = 0.55000f * b[4] + w * 0.5329522f;
		b[5] = -0.7616f * b[5] - w * 0.0168980f;
		float p = b[0] + b[1] + b[2] + b[3] + b[4] + b[5] + b[6] + w * 0.5362f;
		b[6] = w * 0.115926f;
		return flush(p) * 0.326f;
	}
	v.brown = flush((v.brown + 0.02f * w) / 1.02f);
	return v.brown * 10.f;
}

/** @brief Shared 32/64-bit processing with sample-accurate events. */
template <class T> void buzz_t::process(T** out, VstInt32 frames) {
	const int kind = option_of(params_[p_noise].load(), 3);
	const int mode = option_of(params_[p_filter].load(), 3);
	cutoff_.target = params_[p_cutoff].load();
	res_.target = params_[p_res].load();
	track_.target = params_[p_track].load();
	const float sr = getSampleRate();
	const float rel = release_s(params_[p_release].load());
	const float fmax = 0.45f * sr;
	for (voice_t& v : voices_)
		v.env.set(sr, attack_s, rel);

	int count = num_events_.load();
	int next = 0;
	for (VstInt32 n = 0; n < frames; n++) {
		while (next < count && events_[next].frame <= n)
			handle(events_[next++]);
		const float base = cutoff_hz(cutoff_.next());
		const float k = damping(res_.next());
		const float trk = track_.next();
		float sum = 0.f;
		for (voice_t& v : voices_) {
			if (!v.env.active()) continue;
			float e = v.env.next();
			if (!v.env.active()) {
				clear_state(v);
				continue;
			}
			float fc = rvx::dsp::clamp(
				tracked_hz(base, (float)v.note, trk), 20.f, fmax);
			float g = std::tan(rvx::dsp::pi * fc / sr);
			float a1 = 1.f / (1.f + g * (g + k));
			float a2 = g * a1, a3 = g * a2;
			float x = noise_sample(v, kind);
			float v3 = x - v.ic2;
			float v1 = a1 * v.ic1 + a2 * v3;
			float v2 = v.ic2 + a2 * v.ic1 + a3 * v3;
			v.ic1 = flush(2.f * v1 - v.ic1);
			v.ic2 = flush(2.f * v2 - v.ic2);
			float y = mode == filter_lp
						  ? v2
						  : (mode == filter_bp ? k * v1 : x - k * v1 - v2);
			sum += y * e * v.velocity;
		}
		float s = std::tanh(sum * voice_gain);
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
