/**
 * @file panel.h
 * @brief Layout and drawing of the editor panel, independent of any window
 * system (shared by the view backends and the offscreen preview tool).
 */
#pragma once

#include "canvas.h"
#include "rvx/ui.h"

namespace rvx::ui::detail {

/** Centre of knob `i` of `n`, in logical pixels. */
void knob_center(int n, int i, float& cx, float& cy);

/** Index of the knob under logical point (x, y), or -1. */
int knob_hit_test(int n, float x, float y);

/**
 * @brief Draws the whole panel.
 * @param c      target, sized width*scale x height*scale
 * @param scale  integer render scale (1 or 2)
 * @param values normalized values, one per knob
 * @param hover  knob under the pointer or -1
 * @param active knob being dragged or -1
 */
void render_panel(canvas_t& c, int scale, const editor_desc_t& d,
	const float* values, int hover, int active, listener_t& l);

} // namespace rvx::ui::detail
