/**
 * @file crush.cpp
 * @brief Crush (VST3 effect): bitcrusher and sample-rate reducer, plus the
 * plugin factory and module entry hooks.
 */
#include "crush.h"

#include "public.sdk/source/main/pluginfactoryvst3.h"

#include <cmath>
#include <cstring>

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace rvx::crush {

bool params_t::save(IBStream* s) const {
	return rvx::vst3::write_pod(s, state_magic) &&
		   rvx::vst3::write_pod(s, state_version) &&
		   rvx::vst3::write_pod(s, bits) &&
		   rvx::vst3::write_pod(s, downsample) &&
		   rvx::vst3::write_pod(s, mix) && rvx::vst3::write_pod(s, bypass);
}

bool params_t::load(IBStream* s) {
	int32 magic = 0, version = 0;
	params_t p;
	if (!rvx::vst3::read_pod(s, magic) || magic != state_magic ||
		!rvx::vst3::read_pod(s, version) || version < 1 ||
		version > state_version)
		return false;
	if (!rvx::vst3::read_pod(s, p.bits) ||
		!rvx::vst3::read_pod(s, p.downsample) ||
		!rvx::vst3::read_pod(s, p.mix) || !rvx::vst3::read_pod(s, p.bypass))
		return false;
	p.bits = rvx::dsp::clamp(p.bits, 0.f, 1.f);
	p.downsample = rvx::dsp::clamp(p.downsample, 0.f, 1.f);
	p.mix = rvx::dsp::clamp(p.mix, 0.f, 1.f);
	p.bypass = p.bypass >= 0.5f ? 1.f : 0.f;
	*this = p;
	return true;
}

processor_t::processor_t() {
	setControllerClass(FUID(RVX_CRUSH_CONTROLLER_UID));
	mix.reset(44100.f, params.mix);
}

tresult PLUGIN_API processor_t::initialize(FUnknown* context) {
	tresult r = AudioEffect::initialize(context);
	if (r != kResultOk) return r;
	addAudioInput(STR16("Stereo In"), SpeakerArr::kStereo);
	addAudioOutput(STR16("Stereo Out"), SpeakerArr::kStereo);
	return kResultOk;
}

tresult PLUGIN_API processor_t::setBusArrangements(SpeakerArrangement* inputs,
	int32 num_ins, SpeakerArrangement* outputs, int32 num_outs) {
	if (num_ins != 1 || num_outs != 1 || inputs[0] != outputs[0])
		return kResultFalse;
	if (inputs[0] != SpeakerArr::kStereo && inputs[0] != SpeakerArr::kMono)
		return kResultFalse;
	return AudioEffect::setBusArrangements(inputs, num_ins, outputs, num_outs);
}

tresult PLUGIN_API processor_t::canProcessSampleSize(int32 symbolic_size) {
	return symbolic_size == kSample32 ? kResultTrue : kResultFalse;
}

tresult PLUGIN_API processor_t::setupProcessing(ProcessSetup& setup) {
	mix.reset((float)setup.sampleRate, params.mix);
	return AudioEffect::setupProcessing(setup);
}

tresult PLUGIN_API processor_t::setActive(TBool state) {
	if (state) reset();
	return AudioEffect::setActive(state);
}

void processor_t::reset() {
	for (int c = 0; c < 2; ++c)
		held[c] = 0.f, counter[c] = 0;
	mix.value = mix.target = params.mix;
}

tresult PLUGIN_API processor_t::setState(IBStream* state) {
	params_t p;
	if (!p.load(state)) return kResultFalse;
	params = p;
	mix.target = params.mix;
	return kResultOk;
}

tresult PLUGIN_API processor_t::getState(IBStream* state) {
	return params.save(state) ? kResultOk : kResultFalse;
}

/** @brief Takes the last point of every queued parameter change. */
void processor_t::apply_changes(IParameterChanges* changes) {
	if (!changes) return;
	for (int32 i = 0; i < changes->getParameterCount(); ++i) {
		IParamValueQueue* q = changes->getParameterData(i);
		int32 n = q ? q->getPointCount() : 0;
		if (n <= 0) continue;
		int32 offset = 0;
		ParamValue v = 0.;
		if (q->getPoint(n - 1, offset, v) != kResultOk) continue;
		float f = rvx::dsp::clamp((float)v, 0.f, 1.f);
		switch (q->getParameterId()) {
		case param_bits:	   params.bits = f; break;
		case param_downsample: params.downsample = f; break;
		case param_mix:		   params.mix = f, mix.target = f; break;
		case param_bypass:	   params.bypass = f >= 0.5f ? 1.f : 0.f; break;
		default:			   break;
		}
	}
}

tresult PLUGIN_API processor_t::process(ProcessData& data) {
	apply_changes(data.inputParameterChanges);

	if (data.numSamples <= 0 || data.numInputs < 1 || data.numOutputs < 1)
		return kResultOk;
	AudioBusBuffers& in = data.inputs[0];
	AudioBusBuffers& out = data.outputs[0];
	int channels =
		in.numChannels < out.numChannels ? in.numChannels : out.numChannels;
	if (channels > 2) channels = 2;

	// Silent input in, silence out (the effect has no tail).
	uint64 all = channels >= 64 ? ~0ull : ((1ull << channels) - 1);
	if ((in.silenceFlags & all) == all) {
		for (int c = 0; c < out.numChannels; ++c)
			if (out.channelBuffers32[c] != in.channelBuffers32[c])
				std::memset(out.channelBuffers32[c], 0,
					sizeof(float) * data.numSamples);
		out.silenceFlags = in.silenceFlags;
		reset();
		return kResultOk;
	}
	out.silenceFlags = 0;

	if (params.bypass >= 0.5f) {
		for (int c = 0; c < channels; ++c)
			if (out.channelBuffers32[c] != in.channelBuffers32[c])
				std::memcpy(out.channelBuffers32[c], in.channelBuffers32[c],
					sizeof(float) * data.numSamples);
		return kResultOk;
	}

	const int bits = bits_of(params.bits);
	const int hold = downsample_of(params.downsample);
	const float steps = (float)((1u << bits) - 1); // quantizer levels - 1

	for (int32 i = 0; i < data.numSamples; ++i) {
		float m = mix.next();
		for (int c = 0; c < channels; ++c) {
			float dry = in.channelBuffers32[c][i];
			if (counter[c] <= 0) {
				float x = rvx::dsp::clamp(dry, -1.f, 1.f) * 0.5f + 0.5f;
				held[c] = std::floor(x * steps + 0.5f) / steps * 2.f - 1.f;
				counter[c] = hold;
			}
			--counter[c];
			out.channelBuffers32[c][i] = dry + (held[c] - dry) * m;
		}
	}
	return kResultOk;
}

tresult PLUGIN_API controller_t::initialize(FUnknown* context) {
	tresult r = EditControllerEx1::initialize(context);
	if (r != kResultOk) return r;

	addUnit(new Unit(STR16("Crusher"), 1));
	auto* bits =
		new RangeParameter(STR16("Bits"), param_bits, STR16("bit"), min_bits,
			max_bits, 8, max_bits - min_bits, ParameterInfo::kCanAutomate, 1);
	parameters.addParameter(bits);

	auto* down = new RangeParameter(STR16("Downsample"), param_downsample,
		STR16("x"), 1, max_downsample, 1, max_downsample - 1,
		ParameterInfo::kCanAutomate, 1);
	parameters.addParameter(down);

	auto* mix = new RangeParameter(STR16("Mix"), param_mix, STR16("%"), 0, 100,
		100, 0, ParameterInfo::kCanAutomate, 1);
	mix->setPrecision(0);
	parameters.addParameter(mix);

	parameters.addParameter(STR16("Bypass"), nullptr, 1, 0,
		ParameterInfo::kCanAutomate | ParameterInfo::kIsBypass, param_bypass,
		1);
	return kResultOk;
}

tresult PLUGIN_API controller_t::setComponentState(IBStream* state) {
	params_t p;
	if (!p.load(state)) return kResultFalse;
	setParamNormalized(param_bits, p.bits);
	setParamNormalized(param_downsample, p.downsample);
	setParamNormalized(param_mix, p.mix);
	setParamNormalized(param_bypass, p.bypass);
	return kResultOk;
}

const rvx::ui::editor_desc_t& controller_t::editor_desc() const {
	static const char* const labels[] = { "BITS", "DOWNSAMPLE", "MIX" };
	static const float defaults[] = { 7.f / 15.f, 0.f, 1.f };
	static const rvx::ui::editor_desc_t desc = { "CRUSH", "VST3 EFFECT",
		rvx::ui::theme_teal, 3, labels, defaults };
	return desc;
}

} // namespace rvx::crush

/** @brief Module load hook (nothing to set up). */
bool InitModule() { return true; }
/** @brief Module unload hook. */
bool DeinitModule() { return true; }

BEGIN_FACTORY_DEF("REverb Examples", "https://github.com/321Proteus/reverb",
	"mailto:noreply@example.com")

DEF_CLASS2(RVX_UID(RVX_CRUSH_PROCESSOR_UID), PClassInfo::kManyInstances,
	kVstAudioEffectClass, "Crush", 0, "Fx|Distortion", "1.0.0",
	kVstVersionString, rvx::crush::processor_t::create)

DEF_CLASS2(RVX_UID(RVX_CRUSH_CONTROLLER_UID), PClassInfo::kManyInstances,
	kVstComponentControllerClass, "Crush Controller", 0, "", "1.0.0",
	kVstVersionString, rvx::crush::controller_t::create)

END_FACTORY
