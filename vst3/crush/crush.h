/**
 * @file crush.h
 * @brief Crush (VST3 effect): ids, parameter layout and classes of the
 * bitcrusher / sample-rate reducer.
 */
#pragma once

#include "rvx/dsp.h"
#include "rvx/vst3.h"

#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "public.sdk/source/vst/vstaudioeffect.h"

namespace rvx::crush {

/** Class ids (also written out literally in the factory). */
/** Expands a four-word uid macro into INLINE_UID arguments. */
#define RVX_UID(...) INLINE_UID(__VA_ARGS__)
#define RVX_CRUSH_PROCESSOR_UID 0x588315EC, 0x63974A32, 0x95A6D591, 0x249945EE
#define RVX_CRUSH_CONTROLLER_UID 0x7E402727, 0x582B47F1, 0x8FAEF41A, 0xE6BD5E38

/** Parameter ids; the first three are the editor's knobs, in order. */
enum param_id_t : Steinberg::Vst::ParamID {
	param_bits = 0,
	param_downsample = 1,
	param_mix = 2,
	param_bypass = 3,
	param_count = 4
};

constexpr int min_bits = 1;
constexpr int max_bits = 16;
constexpr int max_downsample = 32;

constexpr Steinberg::int32 state_magic = 0x48535243; // 'CRSH'
constexpr Steinberg::int32 state_version = 1;

/** Parameter values as the normalized numbers hosts see. */
struct params_t {
	float bits = 0.5f;		///< 1..16 bits
	float downsample = 0.f; ///< 1..32x
	float mix = 1.f;		///< dry/wet
	float bypass = 0.f;		///< 0/1

	/** @brief Writes the versioned state blob. */
	bool save(Steinberg::IBStream* s) const;
	/** @brief Reads a state blob (any version up to the current one). */
	bool load(Steinberg::IBStream* s);
};

/** Bit depth for a normalized Bits value. */
inline int bits_of(float n) {
	return min_bits +
		   (int)(rvx::dsp::clamp(n, 0.f, 1.f) * (max_bits - min_bits) + 0.5f);
}
/** Hold length in samples for a normalized Downsample value. */
inline int downsample_of(float n) {
	return 1 +
		   (int)(rvx::dsp::clamp(n, 0.f, 1.f) * (max_downsample - 1) + 0.5f);
}

/** The audio side: stereo in/out, sample & hold plus quantizer. */
class processor_t : public Steinberg::Vst::AudioEffect {
public:
	processor_t();

	/** @brief Factory entry. */
	static Steinberg::FUnknown* create(void*) {
		return static_cast<Steinberg::Vst::IAudioProcessor*>(new processor_t);
	}

	Steinberg::tresult PLUGIN_API initialize(
		Steinberg::FUnknown* context) SMTG_OVERRIDE;
	Steinberg::tresult PLUGIN_API setBusArrangements(
		Steinberg::Vst::SpeakerArrangement* inputs, Steinberg::int32 num_ins,
		Steinberg::Vst::SpeakerArrangement* outputs,
		Steinberg::int32 num_outs) SMTG_OVERRIDE;
	Steinberg::tresult PLUGIN_API canProcessSampleSize(
		Steinberg::int32 symbolic_size) SMTG_OVERRIDE;
	Steinberg::tresult PLUGIN_API setupProcessing(
		Steinberg::Vst::ProcessSetup& setup) SMTG_OVERRIDE;
	Steinberg::tresult PLUGIN_API setActive(
		Steinberg::TBool state) SMTG_OVERRIDE;
	Steinberg::tresult PLUGIN_API process(
		Steinberg::Vst::ProcessData& data) SMTG_OVERRIDE;
	Steinberg::tresult PLUGIN_API setState(
		Steinberg::IBStream* state) SMTG_OVERRIDE;
	Steinberg::tresult PLUGIN_API getState(
		Steinberg::IBStream* state) SMTG_OVERRIDE;

private:
	void apply_changes(Steinberg::Vst::IParameterChanges* changes);
	void reset();

	params_t params;
	rvx::dsp::smoother_t mix;
	float held[2] = { 0.f, 0.f };
	int counter[2] = { 0, 0 };
};

/** The UI side: parameters, state restore and the editor. */
class controller_t : public rvx::vst3::controller_base_t {
public:
	/** @brief Factory entry. */
	static Steinberg::FUnknown* create(void*) {
		return static_cast<Steinberg::Vst::IEditController*>(new controller_t);
	}

	Steinberg::tresult PLUGIN_API initialize(
		Steinberg::FUnknown* context) SMTG_OVERRIDE;
	Steinberg::tresult PLUGIN_API setComponentState(
		Steinberg::IBStream* state) SMTG_OVERRIDE;
	const rvx::ui::editor_spec_t& editor_spec() const override;
};

} // namespace rvx::crush
