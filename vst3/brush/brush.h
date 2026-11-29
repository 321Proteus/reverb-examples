/**
 * @file brush.h
 * @brief Brush (VST3 instrument): ids, parameter layout and classes of the
 * 8-voice oscillator pad, including the controller-to-processor note channel
 * used by the editor's on-screen keyboard.
 */
#pragma once

#include "rvx/dsp.h"
#include "rvx/vst3.h"

#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstmessage.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "public.sdk/source/vst/vstaudioeffect.h"

#include <atomic>

namespace rvx::brush {

/** Class ids (also written out literally in the factory). */
/** Expands a four-word uid macro into INLINE_UID arguments. */
#define RVX_UID(...) INLINE_UID(__VA_ARGS__)
#define RVX_BRUSH_PROCESSOR_UID 0x2FCB1262, 0x00FA4988, 0x8C210182, 0xD20ADB16
#define RVX_BRUSH_CONTROLLER_UID 0x8C1FEC93, 0xF76E45DE, 0xBAEAA70D, 0x131F65A0

/** Parameter ids, in editor control order. */
enum param_id_t : Steinberg::Vst::ParamID {
	param_wave = 0,
	param_tone = 1,
	param_attack = 2,
	param_release = 3,
	param_count = 4
};

/** Oscillator shapes of the Wave parameter. */
enum wave_t { wave_sine = 0, wave_square = 1, wave_saw = 2, wave_count = 3 };

constexpr int num_voices = 8;
constexpr double min_attack_ms = 5., max_attack_ms = 4000.;
constexpr double min_release_ms = 20., max_release_ms = 8000.;

constexpr Steinberg::int32 state_magic = 0x48535242; // 'BRSH'
constexpr Steinberg::int32 state_version = 2;

/** Default normalized values: saw, half open, soft attack, medium release. */
constexpr float default_wave = 1.f, default_tone = 0.5f, default_attack = 0.4f,
				default_release = 0.55f;

/** Message the controller sends for editor key presses. */
constexpr const char* note_message_id = "rvx.note";
/** MIDI channel the editor keyboard plays on (host events use 0..15). */
constexpr int ui_channel = 100;
/** `key` value that releases every key the editor is holding. */
constexpr int all_keys_off = -1;

/** Wave index (0..2) of a normalized Wave value. */
inline int wave_of(float n) {
	return (int)(rvx::dsp::clamp(n, 0.f, 1.f) * (wave_count - 1) + 0.5f);
}

/** Parameter values as the normalized numbers hosts see. */
struct params_t {
	float wave = default_wave;
	float tone = default_tone;
	float attack = default_attack;
	float release = default_release;

	/** @brief Writes the versioned state blob. */
	bool save(Steinberg::IBStream* s) const;
	/** @brief Reads a state blob (version 1 or 2). */
	bool load(Steinberg::IBStream* s);
};

/** One key event from the editor, queued for the audio thread. */
struct ui_note_t {
	int key = 0; ///< MIDI note, or all_keys_off
	float velocity = 0.f;
	bool on = false;
};

/** Lock-free single-producer/single-consumer queue of editor key events. */
class note_queue_t {
public:
	/** @brief UI thread: false when the queue is full. */
	bool push(const ui_note_t& n);
	/** @brief Audio thread: false when the queue is empty. */
	bool pop(ui_note_t& n);

private:
	static constexpr unsigned capacity = 256; ///< power of two
	ui_note_t items[capacity];
	std::atomic<unsigned> head{ 0 }, tail{ 0 };
};

/** One pad voice: PolyBLEP oscillator, low-pass, AR envelope. */
struct voice_t {
	int note = -1; ///< MIDI pitch, -1 when free
	int channel = 0;
	std::uint32_t age = 0; ///< allocation order, for stealing
	float velocity = 0.f;
	float gain = 0.f;
	float pan_l = 0.7f, pan_r = 0.7f;
	float phase = 0.f, dt = 0.f; ///< oscillator phase (0..1) and increment
	float ic1 = 0.f, ic2 = 0.f;	 ///< TPT low-pass state
	float g = 0.f, k = 1.f;		 ///< TPT coefficients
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
	/** @brief Receives "rvx.note" messages from the controller (UI thread). */
	Steinberg::tresult PLUGIN_API notify(
		Steinberg::Vst::IMessage* message) SMTG_OVERRIDE;

private:
	void apply_changes(Steinberg::Vst::IParameterChanges* changes);
	void update_voices();
	void tune_voice(voice_t& v) const;
	void handle_event(const Steinberg::Vst::Event& e);
	void drain_queue();
	void note_on(int channel, int note, float velocity);
	void note_off(int channel, int note);
	void render(float* left, float* right, Steinberg::int32 count);
	bool any_active() const;

	params_t params;
	float sample_rate = 44100.f;
	std::uint32_t next_age = 0;
	voice_t voices[num_voices];
	note_queue_t queue;
};

/** The UI side: parameters, state restore, editor and keyboard messages. */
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
	void on_note(int key, float velocity, bool on) override;
	void on_editor_closed() override;

private:
	void send_note(int key, float velocity, bool on);
};

} // namespace rvx::brush
