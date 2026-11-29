/**
 * @file fuzz.h
 * @brief Fuzz: VST2 asymmetric tanh fuzz effect with a one-pole tone filter and
 * a smooth bypass.
 */
#pragma once

#include <atomic>

#include "fuzz_params.h"
#include "rvx_vst2.h"
#include "rvx/dsp.h"

namespace rvx::fuzz {

/** @brief Serialized state (little-endian host layout, versioned). */
struct chunk_t {
	std::uint32_t magic;
	std::uint32_t version;
	float params[num_params];
};

/** @brief The Fuzz effect. */
class fuzz_t : public AudioEffectX {
public:
	explicit fuzz_t(audioMasterCallback master);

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
	template <class T> void process(T** in, T** out, VstInt32 frames);

	std::atomic<float> params_[num_params];
	chunk_t chunk_;
	rvx::vst2::editor_bridge_t* bridge_;

	rvx::dsp::smoother_t drive_, tone_, level_, active_;
	float lp_[2];
};

} // namespace rvx::fuzz
