/**
 * @file brush.h
 * @brief Brush (VST3 instrument): ids, parameter layout and classes of the
 * 8-voice filtered-noise pad.
 */
#pragma once

#include "rvx/dsp.h"
#include "rvx/vst3.h"

#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "public.sdk/source/vst/vstaudioeffect.h"

namespace rvx::brush {

/** Class ids (also written out literally in the factory). */
/** Expands a four-word uid macro into INLINE_UID arguments. */
#define RVX_UID(...) INLINE_UID(__VA_ARGS__)
#define RVX_BRUSH_PROCESSOR_UID 0x2FCB1262, 0x00FA4988, 0x8C210182, 0xD20ADB16
#define RVX_BRUSH_CONTROLLER_UID 0x8C1FEC93, 0xF76E45DE, 0xBAEAA70D, 0x131F65A0

/** Parameter ids, in editor knob order. */
enum param_id_t : Steinberg::Vst::ParamID {
	param_color = 0,
	param_attack = 1,
	param_release = 2,
	param_count = 3
};

constexpr int num_voices = 8;
constexpr double min_attack_ms = 5., max_attack_ms = 4000.;
constexpr double min_release_ms = 20., max_release_ms = 8000.;

constexpr Steinberg::int32 state_magic = 0x48535242; // 'BRSH'
constexpr Steinberg::int32 state_version = 1;

/** Default normalized values: mid colour, slow attack, long release. */
constexpr float default_color = 0.4f, default_attack = 0.6f,
				default_release = 0.7f;

/** Parameter values as the normalized numbers hosts see. */
struct params_t {
	float color = default_color;
	float attack = default_attack;
	float release = default_release;

	/** @brief Writes the versioned state blob. */
	bool save(Steinberg::IBStream* s) const;
	/** @brief Reads a state blob (any version up to the current one). */
	bool load(Steinberg::IBStream* s);
};

/** One pad voice: noise through a band-pass tuned to the note. */
struct voice_t {
	int note = -1; ///< MIDI pitch, -1 when free
	int channel = 0;
	std::uint32_t age = 0; ///< allocation order, for stealing
	float gain = 0.f;	   ///< velocity
	float pan_l = 0.7f, pan_r = 0.7f;
	float ic1 = 0.f, ic2 = 0.f; ///< TPT state-variable filter state
	float g = 0.f, k = 1.f, norm = 1.f;
	rvx::dsp::noise_t noise;
	rvx::dsp::ar_env_t env;
};

/** The audio side: event input, stereo output. */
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
	void update_voices();
	void handle_event(const Steinberg::Vst::Event& e);
	void note_on(int channel, int note, float velocity);
	void note_off(int channel, int note);
	void render(float* left, float* right, Steinberg::int32 count);
	bool any_active() const;

	params_t params;
	float sample_rate = 44100.f;
	std::uint32_t next_age = 0;
	voice_t voices[num_voices];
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
	const rvx::ui::editor_desc_t& editor_desc() const override;
};

} // namespace rvx::brush
