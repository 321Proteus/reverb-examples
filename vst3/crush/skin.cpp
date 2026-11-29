/**
 * @file skin.cpp
 * @brief Crush's editor: the classic teal panel with three knobs. No plugin
 * SDK here, so the preview tool can link it.
 */
#include "rvx/widgets.h"

#include <cmath>
#include <cstdio>

namespace {

using rvx::ui::param_desc_t;

/** Bits: 1..16, as the controller's RangeParameter. */
void format_bits(float n, char* out, std::size_t size) {
	std::snprintf(out, size, "%d bit", 1 + (int)(n * 15.f + 0.5f));
}

/** Downsample: hold length 1..32 samples. */
void format_downsample(float n, char* out, std::size_t size) {
	std::snprintf(out, size, "%dx", 1 + (int)(n * 31.f + 0.5f));
}

/** Mix: dry/wet percent. */
void format_mix(float n, char* out, std::size_t size) {
	std::snprintf(out, size, "%d%%", (int)(n * 100.f + 0.5f));
}

const param_desc_t params[] = {
	{ "BITS", 7.f / 15.f, 0, nullptr, format_bits },
	{ "DOWNSAMPLE", 0.f, 0, nullptr, format_downsample },
	{ "MIX", 1.f, 0, nullptr, format_mix },
};

const rvx::ui::skin_t& crush_skin() {
	static const rvx::ui::widgets::classic_skin_t skin(
		"CRUSH", "VST3 EFFECT", rvx::ui::theme_teal, 3);
	return skin;
}

} // namespace

RVX_EDITOR_SPEC(crush, params, 3, crush_skin())
