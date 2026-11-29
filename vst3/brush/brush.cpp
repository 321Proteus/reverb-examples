/**
 * @file brush.cpp
 * @brief Brush (VST3 instrument): polyphonic soft pad from band-passed noise,
 * plus the plugin factory and module entry hooks.
 */
#include "brush.h"

#include "public.sdk/source/main/pluginfactoryvst3.h"

#include <cmath>
#include <cstring>

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace rvx::brush {

bool params_t::save(IBStream* s) const {
	return rvx::vst3::write_pod(s, state_magic) &&
		   rvx::vst3::write_pod(s, state_version) &&
		   rvx::vst3::write_pod(s, color) && rvx::vst3::write_pod(s, attack) &&
		   rvx::vst3::write_pod(s, release);
}

bool params_t::load(IBStream* s) {
	int32 magic = 0, version = 0;
	params_t p;
	if (!rvx::vst3::read_pod(s, magic) || magic != state_magic ||
		!rvx::vst3::read_pod(s, version) || version < 1 ||
		version > state_version)
		return false;
	if (!rvx::vst3::read_pod(s, p.color) || !rvx::vst3::read_pod(s, p.attack) ||
		!rvx::vst3::read_pod(s, p.release))
		return false;
	p.color = rvx::dsp::clamp(p.color, 0.f, 1.f);
	p.attack = rvx::dsp::clamp(p.attack, 0.f, 1.f);
	p.release = rvx::dsp::clamp(p.release, 0.f, 1.f);
	*this = p;
	return true;
}

processor_t::processor_t() {
	setControllerClass(FUID(RVX_BRUSH_CONTROLLER_UID));
	for (int i = 0; i < num_voices; ++i)
		voices[i].noise.state =
			0x9E3779B9u + 0x01000193u * (std::uint32_t)(i + 1);
}

tresult PLUGIN_API processor_t::initialize(FUnknown* context) {
	tresult r = AudioEffect::initialize(context);
	if (r != kResultOk) return r;
	addEventInput(STR16("Event In"), 1);
	addAudioOutput(STR16("Stereo Out"), SpeakerArr::kStereo);
	return kResultOk;
}

tresult PLUGIN_API processor_t::setBusArrangements(SpeakerArrangement* inputs,
	int32 num_ins, SpeakerArrangement* outputs, int32 num_outs) {
	if (num_ins != 0 || num_outs != 1 || outputs[0] != SpeakerArr::kStereo)
		return kResultFalse;
	return AudioEffect::setBusArrangements(inputs, num_ins, outputs, num_outs);
}

tresult PLUGIN_API processor_t::canProcessSampleSize(int32 symbolic_size) {
	return symbolic_size == kSample32 ? kResultTrue : kResultFalse;
}

tresult PLUGIN_API processor_t::setupProcessing(ProcessSetup& setup) {
	sample_rate = (float)setup.sampleRate;
	update_voices();
	return AudioEffect::setupProcessing(setup);
}

tresult PLUGIN_API processor_t::setActive(TBool state) {
	if (state)
		for (voice_t& v : voices)
			v.note = -1, v.env.stage = rvx::dsp::ar_env_t::idle,
			v.env.level = 0.f, v.ic1 = v.ic2 = 0.f;
	return AudioEffect::setActive(state);
}

tresult PLUGIN_API processor_t::setState(IBStream* state) {
	params_t p;
	if (!p.load(state)) return kResultFalse;
	params = p;
	update_voices();
	return kResultOk;
}

tresult PLUGIN_API processor_t::getState(IBStream* state) {
	return params.save(state) ? kResultOk : kResultFalse;
}

/** @brief Pushes envelope times and filter resonance into every voice. */
void processor_t::update_voices() {
	const float a = (float)rvx::vst3::log_plain(
						params.attack, min_attack_ms, max_attack_ms) *
					0.001f;
	const float r = (float)rvx::vst3::log_plain(
						params.release, min_release_ms, max_release_ms) *
					0.001f;
	// Color: damped and breathy at 0, ringing and bright at 1.
	const float q = 1.5f + params.color * params.color * 60.f;
	for (voice_t& v : voices) {
		v.env.set(sample_rate, a, r);
		v.k = 1.f / q;
		if (v.note >= 0) {
			const float hz = rvx::dsp::note_to_hz((float)v.note);
			v.g = std::tan(rvx::dsp::pi *
						   rvx::dsp::clamp(hz / sample_rate, 0.0005f, 0.45f));
			// Level compensation: narrower band needs more gain for equal
			// loudness.
			const float fraction = rvx::dsp::clamp(
				rvx::dsp::pi * hz * v.k / sample_rate, 0.0005f, 1.f);
			v.norm = 0.2f * std::sqrt(3.f / fraction);
		}
	}
}

void processor_t::note_on(int channel, int note, float velocity) {
	voice_t* pick = nullptr;
	for (voice_t& v : voices)
		if (v.note == note && v.channel == channel) pick = &v;
	for (voice_t& v : voices)
		if (!pick && !v.env.active()) pick = &v;
	if (!pick) {
		pick = &voices[0];
		for (voice_t& v : voices)
			if (v.age < pick->age) pick = &v;
	}
	pick->note = note;
	pick->channel = channel;
	pick->age = ++next_age;
	pick->gain = 0.25f + 0.75f * velocity;
	pick->ic1 = pick->ic2 = 0.f;
	const float pan =
		(float)((note * 7) % 12) / 11.f; // spread notes across the field
	pick->pan_l = std::cos(pan * rvx::dsp::pi * 0.5f);
	pick->pan_r = std::sin(pan * rvx::dsp::pi * 0.5f);
	pick->env.level = 0.f;
	pick->env.gate_on();
	update_voices();
}

void processor_t::note_off(int channel, int note) {
	for (voice_t& v : voices)
		if (v.note == note && v.channel == channel &&
			v.env.stage != rvx::dsp::ar_env_t::release)
			v.env.gate_off();
}

void processor_t::handle_event(const Event& e) {
	if (e.type == Event::kNoteOnEvent) {
		if (e.noteOn.velocity <= 0.f)
			note_off(e.noteOn.channel, e.noteOn.pitch);
		else
			note_on(e.noteOn.channel, e.noteOn.pitch, e.noteOn.velocity);
	} else if (e.type == Event::kNoteOffEvent) {
		note_off(e.noteOff.channel, e.noteOff.pitch);
	}
}

bool processor_t::any_active() const {
	for (const voice_t& v : voices)
		if (v.env.active()) return true;
	return false;
}

/** @brief Adds `count` samples of every sounding voice to the buffers. */
void processor_t::render(float* left, float* right, int32 count) {
	for (voice_t& v : voices) {
		if (!v.env.active()) {
			v.note = -1;
			continue;
		}
		const float a1 = 1.f / (1.f + v.g * (v.g + v.k));
		const float amp = v.gain * v.norm * 0.06f;
		for (int32 i = 0; i < count; ++i) {
			// Topology-preserving state-variable filter, band-pass tap.
			const float x = v.noise.next();
			const float hp = (x - (v.g + v.k) * v.ic1 - v.ic2) * a1;
			const float bp = v.g * hp + v.ic1;
			v.ic1 = v.g * hp + bp;
			const float lp = v.g * bp + v.ic2;
			v.ic2 = v.g * bp + lp;
			const float s = bp * v.env.next() * amp;
			left[i] += s * v.pan_l;
			right[i] += s * v.pan_r;
		}
		if (!v.env.active()) v.note = -1;
	}
}

/** @brief Takes the last point of every queued parameter change. */
void processor_t::apply_changes(IParameterChanges* changes) {
	if (!changes) return;
	bool dirty = false;
	for (int32 i = 0; i < changes->getParameterCount(); ++i) {
		IParamValueQueue* q = changes->getParameterData(i);
		int32 n = q ? q->getPointCount() : 0;
		if (n <= 0) continue;
		int32 offset = 0;
		ParamValue v = 0.;
		if (q->getPoint(n - 1, offset, v) != kResultOk) continue;
		float f = rvx::dsp::clamp((float)v, 0.f, 1.f);
		switch (q->getParameterId()) {
		case param_color:	params.color = f, dirty = true; break;
		case param_attack:	params.attack = f, dirty = true; break;
		case param_release: params.release = f, dirty = true; break;
		default:			break;
		}
	}
	if (dirty) update_voices();
}

tresult PLUGIN_API processor_t::process(ProcessData& data) {
	apply_changes(data.inputParameterChanges);

	if (data.numOutputs < 1 || data.outputs[0].numChannels < 1 ||
		data.numSamples <= 0)
		return kResultOk;
	AudioBusBuffers& out = data.outputs[0];
	float* left = out.channelBuffers32[0];
	float* right = out.numChannels > 1 ? out.channelBuffers32[1] : nullptr;
	std::memset(left, 0, sizeof(float) * data.numSamples);
	if (right) std::memset(right, 0, sizeof(float) * data.numSamples);
	float scratch[4096] = {};
	// Mono hosts get the left bus only; a scratch right channel absorbs the
	// pan.
	float* r_out = right;

	// Render in segments between events so notes start sample-accurately.
	IEventList* events = data.inputEvents;
	const int32 n_events = events ? events->getEventCount() : 0;
	int32 pos = 0;
	auto render_to = [&](int32 end) {
		while (pos < end) {
			int32 chunk = end - pos;
			if (!r_out && chunk > 4096) chunk = 4096;
			render(left + pos, r_out ? r_out + pos : scratch, chunk);
			if (!r_out) std::memset(scratch, 0, sizeof(float) * chunk);
			pos += chunk;
		}
	};
	for (int32 i = 0; i < n_events; ++i) {
		Event e;
		if (events->getEvent(i, e) != kResultOk) continue;
		int32 at = e.sampleOffset < 0
					   ? 0
					   : (e.sampleOffset > data.numSamples ? data.numSamples
														   : e.sampleOffset);
		if (at > pos) render_to(at);
		handle_event(e);
	}
	render_to(data.numSamples);

	// Soft-limit the sum of the voices.
	for (int32 i = 0; i < data.numSamples; ++i) {
		left[i] = std::tanh(left[i]);
		if (right) right[i] = std::tanh(right[i]);
	}
	out.silenceFlags = any_active() ? 0 : (out.numChannels >= 2 ? 3 : 1);
	return kResultOk;
}

tresult PLUGIN_API controller_t::initialize(FUnknown* context) {
	tresult r = EditControllerEx1::initialize(context);
	if (r != kResultOk) return r;

	addUnit(new Unit(STR16("Pad"), 1));
	auto* color = new RangeParameter(STR16("Color"), param_color, STR16("%"), 0,
		100, default_color * 100., 0, ParameterInfo::kCanAutomate, 1);
	color->setPrecision(0);
	parameters.addParameter(color);
	parameters.addParameter(new rvx::vst3::log_param_t(STR16("Attack"),
		param_attack, STR16("ms"), min_attack_ms, max_attack_ms,
		rvx::vst3::log_plain(default_attack, min_attack_ms, max_attack_ms), 1));
	parameters.addParameter(new rvx::vst3::log_param_t(STR16("Release"),
		param_release, STR16("ms"), min_release_ms, max_release_ms,
		rvx::vst3::log_plain(default_release, min_release_ms, max_release_ms),
		1));
	return kResultOk;
}

tresult PLUGIN_API controller_t::setComponentState(IBStream* state) {
	params_t p;
	if (!p.load(state)) return kResultFalse;
	setParamNormalized(param_color, p.color);
	setParamNormalized(param_attack, p.attack);
	setParamNormalized(param_release, p.release);
	return kResultOk;
}

const rvx::ui::editor_desc_t& controller_t::editor_desc() const {
	static const char* const labels[] = { "COLOR", "ATTACK", "RELEASE" };
	static const float defaults[] = { default_color, default_attack,
		default_release };
	static const rvx::ui::editor_desc_t desc = { "BRUSH", "VST3 INSTRUMENT",
		rvx::ui::theme_teal, 3, labels, defaults };
	return desc;
}

} // namespace rvx::brush

/** @brief Module load hook (nothing to set up). */
bool InitModule() { return true; }
/** @brief Module unload hook. */
bool DeinitModule() { return true; }

BEGIN_FACTORY_DEF("REverb Examples", "https://github.com/321Proteus/reverb",
	"mailto:noreply@example.com")

DEF_CLASS2(RVX_UID(RVX_BRUSH_PROCESSOR_UID), PClassInfo::kManyInstances,
	kVstAudioEffectClass, "Brush", 0, "Instrument|Synth", "1.0.0",
	kVstVersionString, rvx::brush::processor_t::create)

DEF_CLASS2(RVX_UID(RVX_BRUSH_CONTROLLER_UID), PClassInfo::kManyInstances,
	kVstComponentControllerClass, "Brush Controller", 0, "", "1.0.0",
	kVstVersionString, rvx::brush::controller_t::create)

END_FACTORY
