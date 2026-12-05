/**
 * @file skin.cpp
 * @brief Thump editor: a warm grey plastic drum machine. A green LCD with
 * the pattern name, flat cream knobs, and a 4 x 16 grid of rubber step pads
 * coloured by drum, with a row of step LEDs that follows the sequencer.
 */
#include "thump_ports.h"

#include "rvx/canvas.h"
#include "rvx/ui.h"
#include "rvx/widgets.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace rvx::thump {

namespace {

using namespace rvx::ui;

constexpr rgb_t body = 0xD9D4C7;
constexpr rgb_t body_dark = 0xB9B3A4;
constexpr rgb_t charcoal = 0x2B2A28;
constexpr rgb_t ink = 0x3C3A36;
constexpr rgb_t lcd = 0xB4C79A;
constexpr rgb_t lcd_ink = 0x26331C;
constexpr rgb_t row_colour[num_drums] = { 0xE0674F, 0xE3B23C, 0x3FA39A,
	0x8C7AC9 };

template <int I> void fmt(float n, char* out, std::size_t size) {
	const float v = ranges[I].from_norm(n);
	switch (I) {
	case 1:	 std::snprintf(out, size, "%+.0f st", v); break;
	case 2:	 std::snprintf(out, size, "%.2fx", v); break;
	case 3:	 std::snprintf(out, size, "%.0f%%", v); break;
	case 5:	 std::snprintf(out, size, "%.1f dB", v); break;
	default: std::snprintf(out, size, "%.0f", v); break;
	}
}

const char* const seq_names[2] = { "OFF", "ON" };

const param_desc_t params[num_editor_params] = {
	{ "KIT", 0.f, 3, kit_names, nullptr },
	{ "TUNE", 0.5f, 25, nullptr, fmt<1> },
	{ "DECAY", ranges[2].to_norm(ranges[2].def), 0, nullptr, fmt<2> },
	{ "SWING", ranges[3].to_norm(ranges[3].def), 0, nullptr, fmt<3> },
	{ "SEQUENCER", 1.f, 2, seq_names, nullptr },
	{ "LEVEL", ranges[5].to_norm(ranges[5].def), 0, nullptr, fmt<5> },
	// Output: no control; the default only shows in the preview
	{ "STEP", ranges[6].to_norm(4.f), 17, nullptr, fmt<6> },
};

enum : int { e_kit, e_tune, e_decay, e_swing, e_seq, e_level, e_step };

constexpr float knob_x[4] = { 300.f, 378.f, 456.f, 534.f };
constexpr int knob_param[4] = { e_tune, e_decay, e_swing, e_level };
constexpr float knob_y = 122.f, knob_r = 20.f;
constexpr float grid_x = 96.f, grid_y = 200.f, grid_w = 520.f, grid_h = 120.f;

class thump_skin_t : public skin_t {
public:
	thump_skin_t() {
		ctl_[0] = { control_kind_t::selector, e_kit,
			{ 24.f, 108.f, 210.f, 28.f } };
		for (int i = 0; i < 4; ++i)
			ctl_[1 + i] = { control_kind_t::knob, knob_param[i],
				{ knob_x[i] - 32.f, knob_y - 28.f, 64.f, 64.f } };
		ctl_[5] = { control_kind_t::toggle, e_seq,
			{ 586.f, 104.f, 40.f, 40.f } };
		ctl_[6] = { control_kind_t::grid, -1,
			{ grid_x, grid_y, grid_w, grid_h } };
		ctl_[6].rows = num_drums;
		ctl_[6].cols = num_steps;
	}
	int width() const override { return 640; }
	int height() const override { return 350; }
	int num_controls() const override { return 7; }
	const control_t& control(int i) const override { return ctl_[i]; }
	int default_cell(int row, int col) const override {
		return row < num_drums && col < num_steps ? default_pattern[row][col]
												  : 0;
	}
	const char* default_text(int slot) const override {
		return slot == 0 ? default_pattern_name : "";
	}

	void draw(canvas_t& c, const editor_state_t& s) const override {
		const float w = 640.f, h = 350.f;
		c.fill(body_dark);
		c.rrect(0.f, 0.f, w, h, 10.f, body);
		c.noise(0.f, 0.f, w, h, 0x000000, 0.05f, 5);
		c.rect(0.f, 70.f, w, 2.f, body_dark);
		c.rect(0.f, 174.f, w, 1.f, body_dark);

		c.text(24.f, 22.f, "THUMP", font_t::pixel, 30.f, charcoal);
		c.text(26.f, 54.f, "DRUM MACHINE", font_t::line, 5.5f, ink,
			align_t::left, 2.4f);
		display(c, s);

		const control_t& kit = ctl_[0];
		const int sel = widgets::step_index(s.value(e_kit), 3);
		c.text(kit.bounds.x, kit.bounds.y - 16.f, "KIT", font_t::line, 5.5f,
			ink, align_t::left, 2.f);
		for (int i = 0; i < 3; ++i) {
			const rect_t r = widgets::selector_segment(kit, 3, i);
			c.rrect(r.x + 2.f, r.y, r.w - 4.f, r.h, 4.f,
				i == sel ? charcoal : body_dark);
			c.text(r.x + r.w * 0.5f, r.y + 10.f, kit_names[i], font_t::line,
				5.5f, i == sel ? body : ink, align_t::center, 1.4f);
		}

		for (int i = 0; i < 4; ++i)
			knob(c, s, knob_x[i], knob_param[i],
				s.hover() == 1 + i || s.active() == 1 + i);
		seq_switch(c, s);
		grid(c, s);
		c.text(w - 24.f, 334.f, "LV2", font_t::line, 5.5f, ink, align_t::right,
			3.f);
	}

private:
	control_t ctl_[7];

	static int step_of(const editor_state_t& s) {
		return int(std::lround(ranges[e_step].from_norm(s.value(e_step))));
	}

	/** The LCD: pattern name, kit and step. */
	static void display(canvas_t& c, const editor_state_t& s) {
		const float x = 300.f, y = 14.f, dw = 316.f, dh = 44.f;
		c.rrect(x - 4.f, y - 4.f, dw + 8.f, dh + 8.f, 6.f, charcoal);
		c.rrect(x, y, dw, dh, 2.f, lcd);
		c.noise(x, y, dw, dh, 0x000000, 0.05f, 9);
		c.text(x + 10.f, y + 7.f, s.text(0), font_t::pixel, 14.f, lcd_ink);
		char line[64];
		const int step = step_of(s);
		const int kit = widgets::step_index(s.value(e_kit), 3);
		if (step >= 0)
			std::snprintf(line, sizeof(line), "%s KIT   STEP %02d",
				kit_names[kit], step + 1);
		else
			std::snprintf(
				line, sizeof(line), "%s KIT   STOPPED", kit_names[kit]);
		c.text(x + 10.f, y + 29.f, line, font_t::line, 5.5f, lcd_ink,
			align_t::left, 1.5f);
	}

	/** A flat cream knob with a charcoal pointer and a coral value arc. */
	static void knob(
		canvas_t& c, const editor_state_t& s, float cx, int p, bool hot) {
		const float v = s.value(p);
		const float a0 = widgets::knob_start;
		const float a = widgets::knob_angle(v);
		c.arc(cx, knob_y, knob_r + 6.f, 3.f, a0, a0 + widgets::knob_sweep,
			body_dark);
		if (v > 0.002f)
			c.arc(cx, knob_y, knob_r + 6.f, 3.f, a0, a, row_colour[0]);
		c.disc_soft(cx + 1.f, knob_y + 2.f, knob_r, 2.f, 0x000000, 0.25f);
		c.disc(cx, knob_y, knob_r, hot ? 0xFFFBF0 : 0xF3EDDD);
		c.ring(cx, knob_y, knob_r, 1.f, body_dark);
		c.line(cx + std::cos(a) * 5.f, knob_y + std::sin(a) * 5.f,
			cx + std::cos(a) * (knob_r - 3.f),
			knob_y + std::sin(a) * (knob_r - 3.f), 2.4f, charcoal);
		char text[32];
		s.value_text(p, text, sizeof(text));
		c.text(cx, knob_y + 32.f, s.param(p).label, font_t::line, 5.f, ink,
			align_t::center, 1.8f);
		c.text(cx, knob_y + 42.f, text, font_t::line, 5.f,
			hot ? row_colour[0] : 0x7A766C, align_t::center, 0.8f);
	}

	/** Sequencer on/off: a square key with a lamp. */
	void seq_switch(canvas_t& c, const editor_state_t& s) const {
		const rect_t& b = ctl_[5].bounds;
		const bool on = s.value(e_seq) > 0.5f;
		c.rrect(b.x, b.y + 2.f, b.w, b.h, 5.f, 0x000000, 0.2f);
		c.rrect(b.x, b.y, b.w, b.h, 5.f, s.hover() == 5 ? 0x3A3936 : charcoal);
		widgets::led(
			c, b.x + b.w * 0.5f, b.y + 14.f, 4.f, on ? 0x7BE35A : 0x34502A, on);
		c.text(b.x + b.w * 0.5f, b.y + 26.f, "SEQ", font_t::line, 5.f, body,
			align_t::center, 1.4f);
		c.text(b.x + b.w * 0.5f, b.y + b.h + 8.f, on ? "PLAYS" : "MIDI ONLY",
			font_t::line, 4.5f, ink, align_t::center, 1.f);
	}

	/** Step LEDs, drum names and the pads. */
	void grid(canvas_t& c, const editor_state_t& s) const {
		const control_t& g = ctl_[6];
		const int step = step_of(s);
		for (int k = 0; k < num_steps; ++k) {
			const rect_t r = widgets::grid_cell(g, 0, k);
			if (k % 4 == 0)
				c.rect(r.x, grid_y - 4.f, r.w * 4.f, grid_h + 8.f, body_dark,
					(k / 4) % 2 ? 0.35f : 0.f);
			const float lx = r.x + r.w * 0.5f;
			widgets::led(c, lx, grid_y - 12.f, 2.6f,
				k == step ? 0xFF3B2A : 0x8A5248, k == step);
			if (k % 4 == 0) {
				char t[4];
				std::snprintf(t, sizeof(t), "%d", k + 1);
				c.text(lx, grid_y - 26.f, t, font_t::line, 4.5f, ink,
					align_t::center);
			}
		}
		for (int d = 0; d < num_drums; ++d) {
			const rect_t r0 = widgets::grid_cell(g, d, 0);
			c.disc(28.f, r0.y + r0.h * 0.5f, 3.5f, row_colour[d]);
			c.text(38.f, r0.y + r0.h * 0.5f - 3.f, drum_names[d], font_t::line,
				5.5f, ink, align_t::left, 1.6f);
			for (int k = 0; k < num_steps; ++k) {
				const rect_t r = widgets::grid_cell(g, d, k);
				const int v = s.cell(d, k);
				const float x = r.x + 3.f, y = r.y + 3.f;
				const float pw = r.w - 6.f, ph = r.h - 6.f;
				c.rrect(x, y + 1.5f, pw, ph, 4.f, 0x000000, 0.18f);
				c.rrect(x, y, pw, ph, 4.f,
					v ? row_colour[d] : (k == step ? 0xCFC8B8 : 0xC5BEAE));
				if (v == 2)
					c.rrect(x + pw * 0.3f, y + ph * 0.3f, pw * 0.4f, ph * 0.4f,
						2.f, 0xFFFFFF, 0.7f);
				if (k == step)
					c.rrect_outline(x - 1.f, y - 1.f, pw + 2.f, ph + 2.f, 5.f,
						1.2f, charcoal, 0.8f);
			}
		}
		c.text(grid_x, grid_y + grid_h + 10.f,
			"CLICK A PAD: OFF / HIT / ACCENT", font_t::line, 4.5f, 0x7A766C,
			align_t::left, 1.2f);
	}
};

const thump_skin_t skin;

} // namespace

} // namespace rvx::thump

RVX_EDITOR_SPEC(
	thump, rvx::thump::params, rvx::thump::num_editor_params, rvx::thump::skin)
