/**
 * @file skin.cpp
 * @brief Brush's editor: "ink on paper". Warm paper, deep ink, line-font
 * lettering and a single vermilion accent; flat shapes only. No plugin SDK
 * here, so the preview tool can link it.
 */
#include "rvx/widgets.h"

#include <cmath>
#include <cstdio>

namespace {

using namespace rvx::ui;

constexpr rgb_t paper = 0xf2ede2;
constexpr rgb_t paper_key = 0xfbf8f0; ///< white keys: a little brighter
constexpr rgb_t ink = 0x1f2a3c;
constexpr rgb_t accent = 0xd6452f; ///< vermilion

constexpr int width = 560, height = 340;
constexpr float margin = 36.f;

constexpr float attack_min_ms = 5.f, attack_max_ms = 4000.f;
constexpr float release_min_ms = 20.f, release_max_ms = 8000.f;

/** Time text: milliseconds below a second, then seconds. */
void format_ms(float ms, char* out, std::size_t size) {
	if (ms < 1000.f) std::snprintf(out, size, "%d ms", (int)(ms + 0.5f));
	else
		std::snprintf(out, size, "%.2f s", ms / 1000.f);
}

void format_tone(float n, char* out, std::size_t size) {
	std::snprintf(out, size, "%d%%", (int)(n * 100.f + 0.5f));
}

void format_attack(float n, char* out, std::size_t size) {
	format_ms(
		attack_min_ms * std::pow(attack_max_ms / attack_min_ms, n), out, size);
}

void format_release(float n, char* out, std::size_t size) {
	format_ms(release_min_ms * std::pow(release_max_ms / release_min_ms, n),
		out, size);
}

const char* const wave_names[] = { "sine", "square", "saw" };

const param_desc_t params[] = {
	{ "wave", 1.f, 3, wave_names, nullptr },
	{ "tone", 0.5f, 0, nullptr, format_tone },
	{ "attack", 0.4f, 0, nullptr, format_attack },
	{ "release", 0.55f, 0, nullptr, format_release },
};

constexpr float knob_cx[3] = { 330.f, 410.f, 490.f };
constexpr float knob_cy = 138.f, knob_r = 24.f;

/** A circle drawn by hand: slightly uneven, not quite closed. */
void sketch_circle(canvas_t& c, float cx, float cy, float r, float thick,
	rgb_t col, float seed) {
	constexpr int n = 44;
	float pts[(n + 1) * 2];
	for (int i = 0; i <= n; ++i) {
		const float t = (float)i / (float)n;
		const float th = 6.5f * t - 1.2f; // overshoots the start a little
		const float rr = r * (1.f + 0.012f * std::sin(2.f * th + seed) +
								 0.009f * std::sin(5.f * th + 2.f * seed)) +
						 0.7f * t;
		pts[i * 2] = cx + rr * std::cos(th);
		pts[i * 2 + 1] = cy + rr * std::sin(th);
	}
	c.polyline(pts, n + 1, thick, col);
}

/** A ruled line with a slight wobble. */
void sketch_rule(
	canvas_t& c, float x0, float x1, float y, float alpha, float seed) {
	constexpr int n = 12;
	float pts[(n + 1) * 2];
	for (int i = 0; i <= n; ++i) {
		const float t = (float)i / (float)n;
		pts[i * 2] = x0 + (x1 - x0) * t;
		pts[i * 2 + 1] = y + 0.6f * std::sin(7.f * t + seed) + 0.5f * t;
	}
	c.polyline(pts, n + 1, 1.1f, ink, alpha);
}

/** Waveform icon `shape` (0 sine, 1 square, 2 saw) centred at (cx, cy). */
void wave_icon(canvas_t& c, float cx, float cy, int shape, rgb_t col) {
	constexpr float hw = 15.f, hh = 7.f;
	if (shape == 0) {
		constexpr int n = 28;
		float pts[n * 2];
		for (int i = 0; i < n; ++i) {
			const float t = (float)i / (float)(n - 1);
			pts[i * 2] = cx - hw + 2.f * hw * t;
			pts[i * 2 + 1] = cy - hh * std::sin(6.2831853f * t);
		}
		c.polyline(pts, n, 1.9f, col);
	} else if (shape == 1) {
		const float pts[] = { cx - hw, cy + hh, cx - hw, cy - hh, cx, cy - hh,
			cx, cy + hh, cx + hw, cy + hh, cx + hw, cy - hh };
		c.polyline(pts, 6, 1.9f, col);
	} else {
		const float pts[] = { cx - hw, cy + hh - 1.f, cx - 1.f, cy - hh,
			cx - 1.f, cy + hh - 1.f, cx + hw, cy - hh };
		c.polyline(pts, 4, 1.9f, col);
	}
}

class brush_skin_t : public skin_t {
public:
	brush_skin_t() {
		controls_[0] = { control_kind_t::selector, 0,
			{ margin, 112.f, 186.f, 52.f } };
		for (int i = 0; i < 3; ++i)
			controls_[1 + i] = { control_kind_t::knob, 1 + i,
				{ knob_cx[i] - 36.f, 100.f, 72.f, 102.f } };
		controls_[4] = { control_kind_t::keyboard, -1,
			{ 25.f, 226.f, 510.f, 92.f }, false, 48, 15 };
	}
	int width() const override { return ::width; }
	int height() const override { return ::height; }
	int num_controls() const override { return 5; }
	const control_t& control(int i) const override { return controls_[i]; }

	void draw(canvas_t& c, const editor_state_t& s) const override {
		c.fill(paper);
		c.noise(0, 0, (float)::width, (float)::height, ink, 0.035f, 11);

		draw_header(c);
		draw_wave(c, s);
		for (int i = 0; i < 3; ++i)
			draw_knob(c, s, 1 + i, knob_cx[i]);
		sketch_rule(c, margin, (float)::width - margin, 210.f, 0.4f, 1.3f);
		draw_keys(c, s);
	}

private:
	static void draw_header(canvas_t& c) {
		const char* name = "brush";
		c.text(
			margin, 24.f, name, font_t::line, 40.f, ink, align_t::left, 1.2f);
		// Brush-stroke underline: a loaded stroke that thins out to a drag.
		c.line(margin + 2.f, 80.f, margin + 150.f, 77.f, 5.f, accent);
		c.line(
			margin + 120.f, 77.5f, margin + 196.f, 79.5f, 3.2f, accent, 0.9f);
		c.line(
			margin + 180.f, 79.5f, margin + 232.f, 80.5f, 1.6f, accent, 0.8f);
		c.line(margin + 20.f, 85.f, margin + 90.f, 84.f, 1.2f, accent, 0.55f);

		const float r = (float)::width - margin;
		c.text(r, 34.f, "oscillator pad", font_t::line, 9.f, ink,
			align_t::right, 1.2f, 0.75f);
		c.text(r, 50.f, "vst3 instrument", font_t::line, 7.f, ink,
			align_t::right, 1.5f, 0.45f);
	}

	void draw_wave(canvas_t& c, const editor_state_t& s) const {
		const control_t& ctl = controls_[0];
		const int sel = widgets::step_index(s.value(0), 3);
		const bool hot = s.hover() == 0 || s.active() == 0;
		for (int i = 0; i < 3; ++i) {
			rect_t r = widgets::selector_segment(ctl, 3, i);
			r.x += 3.f, r.y += 0.f, r.w -= 6.f;
			if (i == sel) {
				c.rrect(r.x, r.y, r.w, r.h, 6.f, ink);
			} else {
				if (hot) c.rrect(r.x, r.y, r.w, r.h, 6.f, ink, 0.05f);
				c.rrect_outline(r.x, r.y, r.w, r.h, 6.f, 1.6f, ink);
			}
			wave_icon(c, r.x + r.w * 0.5f, r.y + r.h * 0.5f, i,
				i == sel ? paper : ink);
		}
		const float mid = ctl.bounds.x + ctl.bounds.w * 0.5f;
		c.text(mid, 176.f, params[0].label, font_t::line, 9.f, ink,
			align_t::center, 1.4f);
		char buf[32];
		s.value_text(0, buf, sizeof buf);
		c.text(mid, 192.f, buf, font_t::line, 8.f, ink, align_t::center, 0.8f,
			0.6f);
	}

	void draw_knob(
		canvas_t& c, const editor_state_t& s, int param, float cx) const {
		const float v = s.value(param);
		const bool hot = s.hover() == param, down = s.active() == param;
		const float ang = widgets::knob_angle(v);

		// Thin accent arc outside the knob over a faint track.
		const float ar = knob_r + 8.f;
		c.arc(cx, knob_cy, ar, 1.2f, widgets::knob_start,
			widgets::knob_start + widgets::knob_sweep, ink, 0.16f);
		if (v > 0.004f)
			c.arc(cx, knob_cy, ar, 2.2f, widgets::knob_start, ang, accent);

		c.disc(cx, knob_cy, knob_r, down ? mix(paper, ink, 0.07f) : paper);
		sketch_circle(c, cx, knob_cy, knob_r, hot || down ? 2.6f : 2.1f, ink,
			(float)param * 1.7f);

		// Pointer: a quick stroke with a little bend in it.
		const float ca = std::cos(ang), sa = std::sin(ang);
		const float bend = 0.9f * (param % 2 ? 1.f : -1.f);
		const float pts[] = { cx + ca * 5.f, knob_cy + sa * 5.f,
			cx + ca * 13.f - sa * bend, knob_cy + sa * 13.f + ca * bend,
			cx + ca * 20.f, knob_cy + sa * 20.f };
		c.polyline(pts, 3, 2.4f, ink);

		c.text(cx, 176.f, params[param].label, font_t::line, 9.f, ink,
			align_t::center, 1.4f);
		char buf[32];
		s.value_text(param, buf, sizeof buf);
		c.text(cx, 192.f, buf, font_t::line, 8.f, ink, align_t::center, 0.8f,
			0.6f);
	}

	void draw_keys(canvas_t& c, const editor_state_t& s) const {
		const control_t& ctl = controls_[4];
		c.rect(ctl.bounds.x - 1.f, ctl.bounds.y - 5.f, ctl.bounds.w + 2.f, 5.f,
			ink);
		widgets::key_t keys[64];
		const int n = widgets::keyboard_keys(ctl, keys, 64);
		for (int pass = 0; pass < 2; ++pass)
			for (int i = 0; i < n; ++i) {
				const widgets::key_t& k = keys[i];
				if (k.black != (pass == 1)) continue;
				const bool held = s.key_down(k.note);
				const rect_t& r = k.r;
				if (!k.black) {
					c.rrect(r.x, r.y, r.w, r.h, 3.f, held ? accent : paper_key);
					c.rrect_outline(r.x, r.y, r.w, r.h, 3.f, 1.2f, ink);
				} else {
					c.rrect(r.x, r.y, r.w, r.h, 2.f, held ? accent : ink);
					if (held)
						c.rrect_outline(r.x, r.y, r.w, r.h, 2.f, 1.2f, ink);
				}
			}
	}

	control_t controls_[5];
};

const skin_t& brush_skin() {
	static const brush_skin_t skin;
	return skin;
}

} // namespace

RVX_EDITOR_SPEC(brush, params, 4, brush_skin())
