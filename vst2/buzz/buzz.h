/**
 * @file buzz.h
 * @brief Buzz: monophonic VST2 PolyBLEP pulse/saw synth with an AR envelope.
 */
#pragma once

#include <atomic>

#include "rvx_vst2.h"
#include "rvx/dsp.h"

namespace rvx::buzz {

/** @brief Parameter indices. */
enum param_t { p_pulse, p_release, p_level, num_params };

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

/** @brief The Buzz synth. */
class buzz_t : public AudioEffectX, private rvx::vst2::param_display_t {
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
	static constexpr int max_held = 16;

	void format_param(int index, float v, char* out, std::size_t size) override;
	void handle(const note_event_t& e);
	void retarget();
	float render();
	template <class T> void process(T** out, VstInt32 frames);

	std::atomic<float> params_[num_params];
	chunk_t chunk_;
	rvx::vst2::editor_bridge_t* bridge_;

	note_event_t events_[max_events];
	std::atomic<int> num_events_;

	int held_[max_held]; ///< held notes, most recent last
	int num_held_;
	float velocity_;
	float phase_, freq_;
	rvx::dsp::smoother_t pulse_, level_;
	rvx::dsp::ar_env_t env_;
};

} // namespace rvx::buzz
