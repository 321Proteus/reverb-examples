/**
 * @file rvx_vst2.h
 * @brief Shared VST2 glue: the editor bridge and small string helpers.
 */
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "audioeffectx.h"
#include "aeffeditor.h"
#include "rvx/ui.h"

namespace rvx::vst2 {

/** @brief Copies a string into a fixed host buffer, always NUL terminated. */
inline void copy_string(char* dst, const char* src, std::size_t max_len) {
	std::size_t i = 0;
	for (; i < max_len && src[i]; i++)
		dst[i] = src[i];
	dst[i] = 0;
}

/**
 * @brief Host texts for a parameter value, taken from the editor spec.
 *
 * The skin's format text ("1.2 kHz") is split at its last space into the
 * display ("1.2") and the label ("kHz"); discrete parameters show their
 * option name and have no label. Both outputs fit the VST2 8-char limit.
 */
inline void param_texts(const rvx::ui::editor_spec_t& spec, int index, float v,
	char* display, char* label) {
	display[0] = label[0] = 0;
	if (index < 0 || index >= spec.num_params) return;
	const rvx::ui::param_desc_t& p = spec.params[index];
	char buf[64] = { 0 };
	if (p.format) {
		p.format(v, buf, sizeof(buf));
		char* sp = std::strrchr(buf, ' ');
		if (sp) {
			*sp = 0;
			copy_string(label, sp + 1, kVstMaxParamStrLen - 1);
		}
	} else if (p.steps >= 2 && p.options) {
		int i = (int)(v * (float)(p.steps - 1) + 0.5f);
		i = i < 0 ? 0 : (i >= p.steps ? p.steps - 1 : i);
		copy_string(buf, p.options[i], sizeof(buf) - 1);
	}
	copy_string(display, buf, kVstMaxParamStrLen - 1);
}

/** @brief Bridges rvx::ui::editor_t to the VST2 AEffEditor interface. */
class editor_bridge_t : public AEffEditor, private rvx::ui::listener_t {
public:
	/** @brief Creates the bridge for the plugin's editor spec. */
	editor_bridge_t(AudioEffectX* fx, const rvx::ui::editor_spec_t& spec);
	~editor_bridge_t() override;

	bool getRect(ERect** rect) override;
	bool open(void* ptr) override;
	void close() override;
	void idle() override;

	/** @brief Host-side parameter change, forwarded to the open editor. */
	void sync(int index, float normalized);

private:
	void begin_edit(int index) override;
	void perform_edit(int index, float normalized) override;
	void end_edit(int index) override;

	AudioEffectX* fx_;
	rvx::ui::editor_t editor_;
	ERect rect_;
};

} // namespace rvx::vst2
