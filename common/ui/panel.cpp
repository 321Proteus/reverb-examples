/**
 * @file panel.cpp
 * @brief Drawing code for the knob panel (background, wordmark, knobs).
 */
#include "panel.h"

#include <algorithm>
#include <cmath>

namespace rvx::ui::detail {

namespace {

constexpr float pi = 3.14159265358979f;
constexpr float margin = 24.f;
constexpr float knob_y = 166.f;
constexpr float body_r = 28.f;
constexpr float track_r = 37.f;
constexpr float sweep_start = 135.f * pi / 180.f;
constexpr float sweep_len = 270.f * pi / 180.f;
constexpr rgb_t white = 0xffffff;
constexpr rgb_t black = 0x000000;

float slot_width(int n) {
	return (static_cast<float>(editor_t::width) - 2.f * margin) /
		   static_cast<float>(n);
}

} // namespace

void knob_center(int n, int i, float& cx, float& cy) {
	cx = margin + slot_width(n) * (static_cast<float>(i) + 0.5f);
	cy = knob_y;
}

int knob_hit_test(int n, float x, float y) {
	if (y < 92.f || y > 236.f) return -1;
	for (int i = 0; i < n; ++i) {
		float cx, cy;
		knob_center(n, i, cx, cy);
		if (std::fabs(x - cx) <= std::min(slot_width(n) * 0.5f, 48.f)) return i;
	}
	return -1;
}

void render_panel(canvas_t& c, int scale, const editor_desc_t& d,
	const float* values, int hover, int active, listener_t& l) {
	const theme_t& t = d.theme;
	const float s = static_cast<float>(scale);
	const int W = c.width(), H = c.height();

	c.gradient_v(0, 0, W, H, t.bg_top, t.bg_bottom);
	// Faint inset frame.
	const rgb_t frame = mix_rgb(t.bg_top, t.accent_dim, 0.5f);
	c.rect(0, 0, W, scale, frame, 0.5f);
	c.rect(0, H - scale, W, scale, black, 0.5f);

	// Wordmark with a soft glow, then subtitle and the accent rule.
	const int tx = static_cast<int>(margin * s);
	const int ty = static_cast<int>(18.f * s);
	const int tscale = 5 * scale, tspace = 5 * scale;
	c.text_glow(tx, ty, d.title, tscale, tspace, 6 * scale, t.accent, 0.55f);
	c.text(tx, ty + 2 * scale, d.title, tscale, tspace, black, black, 0.45f);
	c.text(tx, ty, d.title, tscale, tspace, mix_rgb(t.accent, white, 0.35f),
		t.accent);
	c.text(tx + scale, static_cast<int>(63.f * s), d.subtitle, 2 * scale,
		3 * scale, t.text_dim, t.text_dim);

	const int rule_y = static_cast<int>(89.f * s);
	const int rule_x0 = tx, rule_x1 = W - tx;
	for (int x = rule_x0; x < rule_x1; ++x) {
		const float f = static_cast<float>(x - rule_x0) /
						static_cast<float>(rule_x1 - rule_x0);
		c.rect(x, rule_y, 1, scale, t.accent, 0.75f * (1.f - f) + 0.08f);
	}
	c.rect(rule_x0, rule_y + scale, rule_x1 - rule_x0, scale, black, 0.35f);

	// Knobs.
	const int n = d.num_params;
	for (int i = 0; i < n; ++i) {
		float lx, ly;
		knob_center(n, i, lx, ly);
		const float cx = lx * s, cy = ly * s;
		const float v = std::min(1.f, std::max(0.f, values[i]));
		const bool lit = (i == hover || i == active);
		const float a0 = sweep_start, a1 = sweep_start + sweep_len;
		const float av = a0 + sweep_len * v;

		// Drop shadow.
		c.disc_soft(cx, cy + 5.f * s, body_r * s, 8.f * s, black, 0.6f);
		// Track and value arc (with glow).
		c.arc(cx, cy, track_r * s, 4.f * s, a0, a1, t.accent_dim,
			lit ? 0.7f : 0.5f);
		if (v > 0.002f) {
			c.arc(cx, cy, track_r * s, 9.f * s, a0, av, t.accent,
				lit ? 0.22f : 0.12f);
			c.arc(cx, cy, track_r * s, 4.f * s, a0, av, t.accent, 1.f);
		}
		// Body: bevelled outer disc and recessed cap.
		c.disc_gradient(cx, cy, body_r * s,
			mix_rgb(t.panel, white, lit ? 0.22f : 0.14f),
			mix_rgb(t.panel, black, 0.45f));
		c.ring(cx, cy, (body_r - 0.5f) * s, 1.f * s,
			lit ? t.accent : t.accent_dim, lit ? 0.7f : 0.8f);
		c.disc_gradient(cx, cy, 22.f * s, mix_rgb(t.panel, black, 0.4f),
			mix_rgb(t.panel, white, 0.05f));
		c.arc(cx, cy, 25.f * s, 1.f * s, 215.f * pi / 180.f, 325.f * pi / 180.f,
			white, 0.14f);
		// Pointer.
		const float ca = std::cos(av), sa = std::sin(av);
		c.line(cx + ca * 9.f * s, cy + sa * 9.f * s, cx + ca * 18.f * s,
			cy + sa * 18.f * s, 3.f * s, t.accent, 1.f);

		// Label above, value below.
		const int ts = 2 * scale;
		const int lw = canvas_t::text_width(d.labels[i], ts, scale);
		c.text(static_cast<int>(cx) - lw / 2, static_cast<int>(104.f * s),
			d.labels[i], ts, scale, t.text, t.text, 1.f);
		char buf[48] = {};
		l.format_value(i, v, buf, sizeof buf);
		const int vw = canvas_t::text_width(buf, ts, 0);
		c.text(static_cast<int>(cx) - vw / 2, static_cast<int>(216.f * s), buf,
			ts, 0, t.text_dim, t.text_dim, 1.f);
	}
}

} // namespace rvx::ui::detail
