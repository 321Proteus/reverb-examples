/**
 * @file widgets.h
 * @brief Building blocks skins draw with. Skins are free to draw everything
 * themselves; these cover the geometry the editor also relies on (knob
 * angles, selector segments, keyboard keys) and a few common pieces.
 */
#pragma once

#include "rvx/canvas.h"
#include "rvx/ui.h"

namespace rvx::ui::widgets {

/** Knob sweep: 270 degrees starting at 7:30. */
constexpr float knob_start = 2.35619449f; // 3/4 pi
constexpr float knob_sweep = 4.71238898f; // 3/2 pi

/** Angle (canvas convention) of a knob showing normalized `v`. */
float knob_angle(float v);

/** Option index of a discrete value with `steps` options. */
int step_index(float v, int steps);
/** Normalized value of option `i` of `steps`. */
float step_value(int i, int steps);

/** Rectangle of segment `i` of a selector control with `steps` segments. */
rect_t selector_segment(const control_t& c, int steps, int i);

/** One key of a keyboard control. */
struct key_t {
	rect_t r;
	int note;
	bool black;
};

/** Keys of a keyboard control: all white keys first, then the black ones. */
int keyboard_keys(const control_t& c, key_t* out, int max);
/** Note under (x, y) (black keys win), or -1; velocity from the y position. */
int keyboard_note_at(const control_t& c, float x, float y, float* velocity);

/** Rectangle of cell (row, col) of a grid control: the bounds split evenly. */
rect_t grid_cell(const control_t& c, int row, int col);

/** Draws a keyboard control with the given colours; held keys use `down`. */
void keyboard(canvas_t& cv, const control_t& c, const editor_state_t& s,
	rgb_t white, rgb_t black, rgb_t down, rgb_t outline);

/** A panel screw with a slot at `angle`. */
void screw(canvas_t& cv, float cx, float cy, float r, rgb_t body, rgb_t slot,
	float angle = 0.6f);

/** An indicator lamp; `on` adds a small halo. */
void led(canvas_t& cv, float cx, float cy, float r, rgb_t c, bool on);

/**
 * @brief The original rvx panel (gradient, glowing wordmark, a row of arc
 * knobs) as a ready skin. Crush keeps this look.
 */
class classic_skin_t : public skin_t {
public:
	/** `num_knobs` knobs for params 0..num_knobs-1, 480 x 260. */
	classic_skin_t(const char* title, const char* subtitle,
		const theme_t& theme, int num_knobs);
	int width() const override { return 480; }
	int height() const override { return 260; }
	int num_controls() const override { return n_; }
	const control_t& control(int i) const override { return controls_[i]; }
	void draw(canvas_t& c, const editor_state_t& s) const override;

private:
	const char* title_;
	const char* subtitle_;
	theme_t theme_;
	int n_;
	control_t controls_[4];
};

} // namespace rvx::ui::widgets
