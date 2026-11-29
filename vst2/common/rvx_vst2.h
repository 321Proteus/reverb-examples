/**
 * @file rvx_vst2.h
 * @brief Shared VST2 glue: the editor bridge and small string/chunk helpers.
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

/** @brief Implemented by a plugin to give the editor its value readouts. */
struct param_display_t {
	virtual ~param_display_t() = default;
	/** @brief Formats parameter @p index at normalized value @p v. */
	virtual void format_param(
		int index, float v, char* out, std::size_t size) = 0;
};

/** @brief Bridges rvx::ui::editor_t to the VST2 AEffEditor interface. */
class editor_bridge_t : public AEffEditor, private rvx::ui::listener_t {
public:
	/** @brief Creates the bridge; @p fx and @p display must outlive it. */
	editor_bridge_t(AudioEffectX* fx, param_display_t* display,
		const rvx::ui::editor_desc_t& desc);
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
	void format_value(
		int index, float normalized, char* out, std::size_t size) override;

	AudioEffectX* fx_;
	param_display_t* display_;
	rvx::ui::editor_t editor_;
	ERect rect_;
};

} // namespace rvx::vst2
