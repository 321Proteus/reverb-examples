/**
 * @file buzz.h
 * @brief Buzz: polyphonic VST2 noise instrument. Each voice is a noise source
 * (white, pink or brown) through a resonant state-variable filter and an AR
 * envelope.
 */
#pragma once

#include <atomic>

#include "buzz_params.h"
#include "rvx_vst2.h"
#include "rvx/dsp.h"

namespace rvx::buzz {

/** @brief Serialized state (host layout, versioned). */
struct chunk_t {
	std::uint32_t magic;
	std::uint32_t version;
	float params[num_params];
};

/** @brief A note event queued for sample-accurate handling. */
struct note_event_t {
	int frame;
	int note;	  ///< 0..127, or -1 for all-notes-off
	int velocity; ///< 0 = note off
};

/** @brief One voice: noise generator, TPT state-variable filter, envelope. */
struct voice_t {
	int note = -1;
	bool gate = false;
	float velocity = 0.f;
	std::uint32_t age = 0; ///< note-on counter, for oldest-steal
	rvx::dsp::ar_env_t env;
	rvx::dsp::noise_t rng;
	float pink[7] = {};
	float brown = 0.f;
	float ic1 = 0.f, ic2 = 0.f; ///< SVF integrator states
};

/** @brief The Buzz synth. */
class buzz_t : public AudioEffectX {
public:
	explicit buzz_t(audioMasterCallback master);

	void setParameter(VstInt32 index, float value) override;
	float getParameter(VstInt32 index) override;
	void getParameterName(VstInt32 index, char* text) override;
	void getParameterLabel(VstInt32 index, char* label) override;
	void getParameterDisplay(VstInt32 index, char* text) override;
	VstInt32 getChunk(void** data, bool isPreset) override;
	VstInt32 setChunk(void* data, VstInt32 size, bool isPreset) override;
	void getProgramName(char* name) override;
	void setSampleRate(float rate) override;
	void resume() override;
	VstInt32 processEvents(VstEvents* events) override;
	bool getEffectName(char* name) override;
	bool getVendorString(char* text) override;
	bool getProductString(char* text) override;
	VstInt32 getVendorVersion() override;
	VstInt32 canDo(char* text) override;
	VstPlugCategory getPlugCategory() override;
	void processReplacing(float** in, float** out, VstInt32 frames) override;
	void processDoubleReplacing(
		double** in, double** out, VstInt32 frames) override;

private:
	static constexpr int max_events = 256;
	static constexpr int num_voices = 8;

	void handle(const note_event_t& e);
	void note_on(int note, int velocity);
	void note_off(int note);
	void silence();
	float noise_sample(voice_t& v, int kind);
	template <class T> void process(T** out, VstInt32 frames);

	std::atomic<float> params_[num_params];
	chunk_t chunk_;
	rvx::vst2::editor_bridge_t* bridge_;

	note_event_t events_[max_events];
	std::atomic<int> num_events_;

	voice_t voices_[num_voices];
	std::uint32_t clock_;
	rvx::dsp::smoother_t cutoff_, res_, track_;
};

} // namespace rvx::buzz
