/**
 * @file skin.cpp
 * @brief Pump editor: a slate rack faceplate. A cream VU meter whose needle
 * shows the gain reduction, an LED ladder for the output level, skirted
 * black knobs, a sync selector and a lit sidechain key button.
 */
#include "pump_ports.h"

#include "rvx/canvas.h"
#include "rvx/ui.h"
#include "rvx/widgets.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace rvx::pump {

namespace {

using namespace rvx::ui;

constexpr rgb_t plate = 0x2E3236;
constexpr rgb_t plate_dark = 0x1E2124;
constexpr rgb_t letter = 0xE8E2D0;
constexpr rgb_t letter_dim = 0x9A9C98;
constexpr rgb_t amber = 0xF0A030;
constexpr rgb_t vu_face = 0xF1E6C8;
constexpr rgb_t vu_ink = 0x2A2620;
constexpr float pi = 3.14159265f;

/** Value text of editor parameter I in plain units. */
template <int I> void fmt(float n, char* out, std::size_t size) {
	const float v = ranges[I].from_norm(n);
	switch (I) {
	case 0:
	case 5:
		if (I == 5 && v <= -89.9f) std::snprintf(out, size, "OFF");
		else
			std::snprintf(out, size, "%.1f dB", v);
		break;
	case 1: std::snprintf(out, size, "%.1f:1", v); break;
	case 2:
	case 3:
		std::snprintf(out, size, v < 10.f ? "%.1f ms" : "%.0f ms", v);
		break;
	case 7:	 std::snprintf(out, size, "+%.1f dB", v); break;
	case 8:	 std::snprintf(out, size, "%.0f ms", v); break;
	case 9:	 std::snprintf(out, size, "-%.1f dB", v); break;
	default: std::snprintf(out, size, "%.1f dB", v); break;
	}
}

const char* const toggle_names[2] = { "MAIN", "SIDE" };

const param_desc_t params[num_editor_params] = {
	{ "THRESHOLD", ranges[0].to_norm(ranges[0].def), 0, nullptr, fmt<0> },
	{ "RATIO", ranges[1].to_norm(ranges[1].def), 0, nullptr, fmt<1> },
	{ "ATTACK", ranges[2].to_norm(ranges[2].def), 0, nullptr, fmt<2> },
	{ "RELEASE", ranges[3].to_norm(ranges[3].def), 0, nullptr, fmt<3> },
	{ "SYNC", 0.f, 5, sync_names, nullptr },
	{ "GATE", ranges[5].to_norm(ranges[5].def), 0, nullptr, fmt<5> },
	{ "KEY", 0.f, 2, toggle_names, nullptr },
	{ "MAKEUP", ranges[7].to_norm(ranges[7].def), 0, nullptr, fmt<7> },
	{ "LOOKAHEAD", ranges[8].to_norm(ranges[8].def), 6, nullptr, fmt<8> },
	// Meters: no control; the defaults only show in the preview
	{ "REDUCTION", ranges[9].to_norm(6.f), 0, nullptr, fmt<9> },
	{ "LEVEL", ranges[10].to_norm(-9.f), 0, nullptr, fmt<10> },
};

enum : int { e_sync = 4, e_side = 6, e_reduction = 9, e_level = 10 };

constexpr float vu_x = 28.f, vu_y = 28.f, vu_w = 220.f, vu_h = 140.f;
constexpr float led_x = 262.f;

struct knob_pos_t {
	int param;
	float x, y;
};
constexpr knob_pos_t knobs[7] = { { 0, 336.f, 74.f }, { 1, 416.f, 74.f },
	{ 2, 496.f, 74.f }, { 3, 576.f, 74.f }, { 5, 336.f, 182.f },
	{ 7, 416.f, 182.f }, { 8, 496.f, 182.f } };
constexpr float knob_r = 21.f;

/** A black knob with a ribbed skirt, a printed scale and a white index. */
void skirted_knob(canvas_t& c, float cx, float cy, float v, bool hot) {
	const float ang = widgets::knob_angle(v);
	for (int i = 0; i <= 10; ++i) {
		const float a = widgets::knob_angle(i / 10.f);
		const float r0 = knob_r + 5.f, r1 = knob_r + (i % 5 ? 8.f : 10.f);
		c.line(cx + std::cos(a) * r0, cy + std::sin(a) * r0,
			cx + std::cos(a) * r1, cy + std::sin(a) * r1, 1.1f, letter_dim);
	}
	c.disc_soft(cx + 1.5f, cy + 2.5f, knob_r + 1.f, 2.5f, 0x000000, 0.5f);
	c.disc(cx, cy, knob_r, 0x141516);
	for (int i = 0; i < 24; ++i) { // skirt ribs
		const float a = i * (2.f * pi / 24.f);
		c.line(cx + std::cos(a) * (knob_r - 4.f),
			cy + std::sin(a) * (knob_r - 4.f), cx + std::cos(a) * knob_r,
			cy + std::sin(a) * knob_r, 1.f, 0x2C2E30);
	}
	c.disc(cx, cy, knob_r - 6.f, hot ? 0x34373A : 0x26282A);
	c.ring(cx, cy, knob_r - 6.f, 1.f, 0x45484C, 0.8f);
	c.line(cx + std::cos(ang) * 4.f, cy + std::sin(ang) * 4.f,
		cx + std::cos(ang) * (knob_r - 1.f),
		cy + std::sin(ang) * (knob_r - 1.f), 2.f, 0xF4F1E8);
}

class pump_skin_t : public skin_t {
public:
	pump_skin_t() {
		for (int i = 0; i < 7; ++i)
			ctl_[i] = { control_kind_t::knob, knobs[i].param,
				{ knobs[i].x - 32.f, knobs[i].y - 30.f, 64.f, 66.f } };
		ctl_[7] = { control_kind_t::selector, e_sync,
			{ vu_x, 200.f, led_x + 14.f - vu_x, 24.f } };
		ctl_[8] = { control_kind_t::toggle, e_side,
			{ 576.f - 30.f, 182.f - 22.f, 60.f, 44.f } };
	}
	int width() const override { return 640; }
	int height() const override { return 300; }
	int num_controls() const override { return 9; }
	const control_t& control(int i) const override { return ctl_[i]; }
	const char* default_text(int slot) const override {
		return slot == 0 ? "120.0" : slot == 1 ? "150" : "";
	}

	void draw(canvas_t& c, const editor_state_t& s) const override {
		const float w = 640.f, h = 300.f;
		c.fill(plate_dark);
		c.rrect(2.f, 2.f, w - 4.f, h - 4.f, 6.f, plate);
		c.noise(2.f, 2.f, w - 4.f, h - 4.f, 0x000000, 0.06f, 7);
		c.rect(2.f, 250.f, w - 4.f, 1.f, 0x000000, 0.35f);
		c.rect(2.f, 251.f, w - 4.f, 1.f, 0xFFFFFF, 0.06f);
		for (int i = 0; i < 4; ++i) { // rack screws
			const float x = (i & 1) ? w - 14.f : 14.f;
			const float y = (i & 2) ? h - 16.f : 16.f;
			widgets::screw(c, x, y, 5.f, 0x9C9FA2, 0x3A3C3E, 0.3f + i);
		}

		vu(c, s);
		leds(c, s);
		for (int i = 0; i < 7; ++i) {
			const int p = knobs[i].param;
			const bool hot = s.hover() == i || s.active() == i;
			const bool synced = p == 3 && s.value(e_sync) > 0.01f;
			skirted_knob(c, knobs[i].x, knobs[i].y, s.value(p), hot);
			char text[32];
			if (synced) std::snprintf(text, sizeof(text), "SYNCED");
			else
				s.value_text(p, text, sizeof(text));
			c.text(knobs[i].x, knobs[i].y + 34.f, s.param(p).label,
				font_t::line, 5.5f, letter, align_t::center, 1.6f);
			c.text(knobs[i].x, knobs[i].y + 44.f, text, font_t::line, 5.f,
				hot ? amber : letter_dim, align_t::center, 0.8f);
		}
		sync_row(c, s);
		key_button(c, s);

		c.text(28.f, 262.f, "PUMP", font_t::pixel, 28.f, letter);
		c.text(132.f, 266.f, "COMPRESSOR", font_t::line, 6.f, letter,
			align_t::left, 2.f);
		c.text(132.f, 278.f, "NOISE GATE / SIDECHAIN", font_t::line, 5.f,
			letter_dim, align_t::left, 1.6f);
		c.text(w - 30.f, 272.f, "LV2", font_t::line, 7.f, amber, align_t::right,
			3.f);
	}

private:
	control_t ctl_[9];

	/** Gain-reduction VU meter: 0 dB at the right, 24 dB at the left. */
	static void vu(canvas_t& c, const editor_state_t& s) {
		c.rrect(vu_x - 3.f, vu_y - 3.f, vu_w + 6.f, vu_h + 6.f, 5.f, 0x0F1011);
		c.rrect(vu_x, vu_y, vu_w, vu_h, 3.f, vu_face);
		c.clip(vu_x, vu_y, vu_w, vu_h);
		const float px = vu_x + vu_w * 0.5f, py = vu_y + vu_h + 52.f;
		const float r = 150.f, a0 = -2.25f, a1 = -0.89f; // 24 dB .. 0 dB
		c.arc(px, py, r, 1.4f, a0, a1, vu_ink);
		c.arc(px, py, r + 3.f, 4.f, a1 - 0.18f, a1, 0xC0392B, 0.85f);
		const int marks[] = { 0, 2, 4, 6, 10, 15, 24 };
		for (int m : marks) {
			const float a = a1 + (a0 - a1) * std::sqrt(m / 24.f);
			c.line(px + std::cos(a) * r, py + std::sin(a) * r,
				px + std::cos(a) * (r + 9.f), py + std::sin(a) * (r + 9.f),
				1.2f, vu_ink);
			char t[8];
			std::snprintf(t, sizeof(t), "%d", m);
			c.text(px + std::cos(a) * (r + 17.f),
				py + std::sin(a) * (r + 17.f) - 3.f, t, font_t::line, 5.5f,
				vu_ink, align_t::center);
		}
		c.text(px, vu_y + 76.f, "GAIN REDUCTION", font_t::line, 5.f, vu_ink,
			align_t::center, 1.6f);
		c.text(px, vu_y + 88.f, "dB", font_t::line, 5.f, vu_ink,
			align_t::center, 1.f);
		const float gr = ranges[e_reduction].from_norm(s.value(e_reduction));
		const float a =
			a1 + (a0 - a1) * std::sqrt(std::clamp(gr, 0.f, 24.f) / 24.f);
		c.line(px + std::cos(a) * 60.f + 1.f, py + std::sin(a) * 60.f + 2.f,
			px + std::cos(a) * (r + 6.f) + 1.f,
			py + std::sin(a) * (r + 6.f) + 2.f, 1.6f, 0x000000, 0.15f);
		c.line(px + std::cos(a) * 60.f, py + std::sin(a) * 60.f,
			px + std::cos(a) * (r + 6.f), py + std::sin(a) * (r + 6.f), 1.4f,
			0x1A1A1A);
		c.clip_reset();
		c.rect(vu_x, vu_y + vu_h - 22.f, vu_w, 22.f, 0x1A1B1C);
		char text[32];
		s.value_text(e_reduction, text, sizeof(text));
		c.text(vu_x + 10.f, vu_y + vu_h - 15.f, "GR", font_t::line, 5.f,
			letter_dim, align_t::left, 1.5f);
		c.text(vu_x + vu_w - 10.f, vu_y + vu_h - 15.f, text, font_t::line, 5.5f,
			amber, align_t::right, 1.f);
	}

	/** Output level as a ladder of 14 LEDs, -60 .. +6 dBFS. */
	static void leds(canvas_t& c, const editor_state_t& s) {
		const float db = ranges[e_level].from_norm(s.value(e_level));
		c.rrect(led_x - 3.f, vu_y - 3.f, 20.f, vu_h + 6.f, 4.f, 0x0F1011);
		const int n = 14;
		const float seg = vu_h / n;
		for (int i = 0; i < n; ++i) {
			const float lo = -60.f + 66.f * i / n;
			const rgb_t col = i >= 12 ? 0xE5452E : i >= 9 ? amber : 0x7BC74D;
			const bool lit = db > lo;
			const float y = vu_y + vu_h - (i + 1) * seg + 1.5f;
			c.rrect(
				led_x + 1.f, y, 12.f, seg - 3.f, 1.5f, col, lit ? 1.f : 0.14f);
		}
		c.text(led_x + 7.f, vu_y + vu_h + 8.f, "OUT", font_t::line, 4.5f,
			letter_dim, align_t::center, 1.f);
	}

	/** Release sync selector and the release it gives at the host tempo. */
	void sync_row(canvas_t& c, const editor_state_t& s) const {
		const control_t& ctl = ctl_[7];
		const int sel = widgets::step_index(s.value(e_sync), 5);
		c.rrect(ctl.bounds.x, ctl.bounds.y, ctl.bounds.w, ctl.bounds.h, 3.f,
			0x1A1B1C);
		for (int i = 0; i < 5; ++i) {
			const rect_t r = widgets::selector_segment(ctl, 5, i);
			if (i == sel)
				c.rrect(r.x + 2.f, r.y + 2.f, r.w - 4.f, r.h - 4.f, 2.f, amber);
			c.text(r.x + r.w * 0.5f, r.y + 8.5f, sync_names[i], font_t::line,
				5.f, i == sel ? plate_dark : letter, align_t::center, 1.2f);
		}
		char text[64];
		if (sel == 0)
			std::snprintf(text, sizeof(text), "RELEASE %s MS, FREE", s.text(1));
		else
			std::snprintf(text, sizeof(text), "%s AT %s BPM = %s MS",
				sync_names[sel], s.text(0), s.text(1));
		c.text(ctl.bounds.x, ctl.bounds.y + 32.f, text, font_t::line, 5.f,
			letter_dim, align_t::left, 1.2f);
	}

	/** Sidechain key: a square lit button. */
	void key_button(canvas_t& c, const editor_state_t& s) const {
		const rect_t& b = ctl_[8].bounds;
		const bool on = s.value(e_side) > 0.5f;
		const bool hot = s.hover() == 8;
		c.rrect(b.x, b.y, b.w, 30.f, 4.f, 0x0F1011);
		c.rrect(b.x + 3.f, b.y + 3.f, b.w - 6.f, 24.f, 3.f,
			on ? amber : (hot ? 0x3A3D40 : 0x2A2C2E));
		c.text(b.x + b.w * 0.5f, b.y + 12.f, on ? "SIDE" : "MAIN", font_t::line,
			5.5f, on ? plate_dark : letter, align_t::center, 1.4f);
		c.text(b.x + b.w * 0.5f, b.y + 36.f, "KEY", font_t::line, 5.5f, letter,
			align_t::center, 1.6f);
	}
};

const pump_skin_t skin;

} // namespace

} // namespace rvx::pump

RVX_EDITOR_SPEC(
	pump, rvx::pump::params, rvx::pump::num_editor_params, rvx::pump::skin)
