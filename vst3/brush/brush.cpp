/**
 * @file brush.cpp
 * @brief Brush (VST3 instrument): polyphonic oscillator pad (sine, PolyBLEP
 * square and saw through a low-pass), an editor keyboard fed through the
 * controller-to-processor connection, plus the plugin factory and module
 * entry hooks.
 */
#include "brush.h"

#include "public.sdk/source/main/pluginfactoryvst3.h"

#include <cmath>
#include <cstring>

RVX_DECLARE_EDITOR_SPEC(brush);

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace rvx::brush {

namespace {

/** Band-limiting correction for a discontinuity at phase 0 (t in 0..1). */
float poly_blep(float t, float dt) {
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

} // namespace

bool note_queue_t::push(const ui_note_t& n) {
	const unsigned h = head.load(std::memory_order_relaxed);
	if (h - tail.load(std::memory_order_acquire) >= capacity) return false;
	items[h & (capacity - 1)] = n;
	head.store(h + 1, std::memory_order_release);
	return true;
}

bool note_queue_t::pop(ui_note_t& n) {
	const unsigned t = tail.load(std::memory_order_relaxed);
	if (t == head.load(std::memory_order_acquire)) return false;
	n = items[t & (capacity - 1)];
	tail.store(t + 1, std::memory_order_release);
	return true;
}

bool params_t::save(IBStream* s) const {
	return rvx::vst3::write_pod(s, state_magic) &&
		   rvx::vst3::write_pod(s, state_version) &&
		   rvx::vst3::write_pod(s, wave) && rvx::vst3::write_pod(s, tone) &&
		   rvx::vst3::write_pod(s, attack) && rvx::vst3::write_pod(s, release);
}

bool params_t::load(IBStream* s) {
	int32 magic = 0, version = 0;
	params_t p;
	if (!rvx::vst3::read_pod(s, magic) || magic != state_magic ||
		!rvx::vst3::read_pod(s, version) || version < 1 ||
		version > state_version)
		return false;
	if (version == 1) {
		// The noise pad stored color, attack, release: color becomes tone.
		if (!rvx::vst3::read_pod(s, p.tone) ||
			!rvx::vst3::read_pod(s, p.attack) ||
			!rvx::vst3::read_pod(s, p.release))
			return false;
	} else if (!rvx::vst3::read_pod(s, p.wave) ||
			   !rvx::vst3::read_pod(s, p.tone) ||
			   !rvx::vst3::read_pod(s, p.attack) ||
			   !rvx::vst3::read_pod(s, p.release))
		return false;
	// Written by hand or by an older build: keep everything in range, and
	// snap the discrete Wave value to one of its steps.
	p.wave = (float)wave_of(p.wave) / (float)(wave_count - 1);
	p.tone = rvx::dsp::clamp(p.tone, 0.f, 1.f);
	p.attack = rvx::dsp::clamp(p.attack, 0.f, 1.f);
	p.release = rvx::dsp::clamp(p.release, 0.f, 1.f);
	*this = p;
	return true;
}

processor_t::processor_t() {
	setControllerClass(FUID(RVX_BRUSH_CONTROLLER_UID));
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
	if (state) {
		for (voice_t& v : voices) {
			v.note = -1;
			v.env.stage = rvx::dsp::ar_env_t::idle;
			v.env.level = 0.f;
			v.ic1 = v.ic2 = 0.f;
		}
		ui_note_t discard;
		while (queue.pop(discard)) {}
	}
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

tresult PLUGIN_API processor_t::notify(IMessage* message) {
	if (!message) return kInvalidArgument;
	const char* id = message->getMessageID();
	if (!id || std::strcmp(id, note_message_id) != 0)
		return AudioEffect::notify(message);
	IAttributeList* a = message->getAttributes();
	int64 key = 0, on = 0;
	double velocity = 0.;
	if (!a || a->getInt("key", key) != kResultOk ||
		a->getInt("on", on) != kResultOk)
		return kResultFalse;
	a->getFloat("velocity", velocity);
	if (key != all_keys_off && (key < 0 || key > 127)) return kResultFalse;
	ui_note_t n;
	n.key = (int)key;
	n.on = on != 0;
	n.velocity = rvx::dsp::clamp((float)velocity, 0.f, 1.f);
	return queue.push(n) ? kResultOk : kResultFalse;
}

/** @brief Envelope times, oscillator step and filter of one voice. */
void processor_t::tune_voice(voice_t& v) const {
	const float a = (float)rvx::vst3::log_plain(
						params.attack, min_attack_ms, max_attack_ms) *
					0.001f;
	const float r = (float)rvx::vst3::log_plain(
						params.release, min_release_ms, max_release_ms) *
					0.001f;
	v.env.set(sample_rate, a, r);
	if (v.note < 0) return;
	const float hz = rvx::dsp::note_to_hz((float)v.note);
	v.dt = rvx::dsp::clamp(hz / sample_rate, 0.0001f, 0.45f);
	// Tone sweeps the cutoff from just above the pitch (nearly a sine) up to
	// five octaves over it; harder keys open it a little further.
	const float open =
		rvx::dsp::clamp(params.tone + 0.15f * v.velocity, 0.f, 1.f);
	float fc = hz * 1.5f * std::pow(32.f, open);
	fc = rvx::dsp::clamp(fc, 20.f, std::fmin(0.42f * sample_rate, 18000.f));
	v.g = std::tan(rvx::dsp::pi * fc / sample_rate);
	v.k = 1.f / 0.85f;
}

/** @brief Re-tunes every voice after a parameter or sample rate change. */
void processor_t::update_voices() {
	for (voice_t& v : voices)
		tune_voice(v);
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
	pick->velocity = velocity;
	pick->gain = 0.25f + 0.75f * velocity;
	pick->phase = 0.f;
	pick->ic1 = pick->ic2 = 0.f;
	const float pan =
		(float)((note * 7) % 12) / 11.f; // spread across the field
	pick->pan_l = std::cos(pan * rvx::dsp::pi * 0.5f);
	pick->pan_r = std::sin(pan * rvx::dsp::pi * 0.5f);
	pick->env.level = 0.f;
	pick->env.gate_on();
	tune_voice(*pick);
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

/** @brief Applies the editor's key events queued since the last block. */
void processor_t::drain_queue() {
	ui_note_t n;
	while (queue.pop(n)) {
		if (n.key == all_keys_off) {
			for (voice_t& v : voices)
				if (v.channel == ui_channel && v.note >= 0 &&
					v.env.stage != rvx::dsp::ar_env_t::release)
					v.env.gate_off();
		} else if (n.on) {
			note_on(ui_channel, n.key, n.velocity > 0.f ? n.velocity : 0.8f);
		} else {
			note_off(ui_channel, n.key);
		}
	}
}

bool processor_t::any_active() const {
	for (const voice_t& v : voices)
		if (v.env.active()) return true;
	return false;
}

/** @brief Adds `count` samples of every sounding voice to the buffers. */
void processor_t::render(float* left, float* right, int32 count) {
	const int shape = wave_of(params.wave);
	for (voice_t& v : voices) {
		if (!v.env.active()) {
			v.note = -1;
			continue;
		}
		const float a1 = 1.f / (1.f + v.g * (v.g + v.k));
		const float amp = v.gain * 0.22f;
		for (int32 i = 0; i < count; ++i) {
			const float p = v.phase;
			float x;
			if (shape == wave_sine) {
				x = std::sin(2.f * rvx::dsp::pi * p);
			} else if (shape == wave_square) {
				float p2 = p + 0.5f;
				if (p2 >= 1.f) p2 -= 1.f;
				x = (p < 0.5f ? 0.7f : -0.7f) +
					0.7f * (poly_blep(p, v.dt) - poly_blep(p2, v.dt));
			} else {
				x = 2.f * p - 1.f - poly_blep(p, v.dt);
			}
			v.phase += v.dt;
			if (v.phase >= 1.f) v.phase -= 1.f;

			// Topology-preserving state-variable filter, low-pass tap.
			const float hp = (x - (v.g + v.k) * v.ic1 - v.ic2) * a1;
			const float bp = v.g * hp + v.ic1;
			v.ic1 = v.g * hp + bp;
			const float lp = v.g * bp + v.ic2;
			v.ic2 = v.g * bp + lp;

			const float s = lp * v.env.next() * amp;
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
		case param_wave:	params.wave = f; break;
		case param_tone:	params.tone = f, dirty = true; break;
		case param_attack:	params.attack = f, dirty = true; break;
		case param_release: params.release = f, dirty = true; break;
		default:			break;
		}
	}
	if (dirty) update_voices();
}

tresult PLUGIN_API processor_t::process(ProcessData& data) {
	apply_changes(data.inputParameterChanges);
	drain_queue();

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
	auto* wave = new StringListParameter(STR16("Wave"), param_wave, nullptr,
		ParameterInfo::kCanAutomate | ParameterInfo::kIsList, 1);
	wave->appendString(STR16("Sine"));
	wave->appendString(STR16("Square"));
	wave->appendString(STR16("Saw"));
	wave->setNormalized(default_wave);
	wave->getInfo().defaultNormalizedValue = default_wave;
	parameters.addParameter(wave);

	auto* tone = new RangeParameter(STR16("Tone"), param_tone, STR16("%"), 0,
		100, default_tone * 100., 0, ParameterInfo::kCanAutomate, 1);
	tone->setPrecision(0);
	parameters.addParameter(tone);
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
	setParamNormalized(param_wave, p.wave);
	setParamNormalized(param_tone, p.tone);
	setParamNormalized(param_attack, p.attack);
	setParamNormalized(param_release, p.release);
	return kResultOk;
}

const rvx::ui::editor_spec_t& controller_t::editor_spec() const {
	return rvx_editor_spec_brush();
}

/** @brief Sends one key event to the processor over the connection point. */
void controller_t::send_note(int key, float velocity, bool on) {
	IMessage* message = allocateMessage();
	if (!message) return;
	FReleaser release(message);
	message->setMessageID(note_message_id);
	if (IAttributeList* a = message->getAttributes()) {
		a->setInt("key", key);
		a->setFloat("velocity", velocity);
		a->setInt("on", on ? 1 : 0);
	}
	sendMessage(message);
}

void controller_t::on_note(int key, float velocity, bool on) {
	send_note(key, velocity, on);
}

void controller_t::on_editor_closed() { send_note(all_keys_off, 0.f, false); }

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
