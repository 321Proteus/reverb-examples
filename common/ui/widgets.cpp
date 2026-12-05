/**
 * @file widgets.cpp
 * @brief Knob/selector/keyboard geometry shared by the editor and the skins,
 * a few drawing helpers and the classic panel skin.
 */
#include "rvx/widgets.h"

#include <algorithm>
#include <cmath>

namespace rvx::ui::widgets {

namespace {
constexpr float pi = 3.14159265358979f;
constexpr rgb_t white = 0xffffff;
constexpr rgb_t black = 0x000000;

float clamp01(float v) { return v < 0.f ? 0.f : (v > 1.f ? 1.f : v); }

/** Semitone offsets of the white keys from C. */
constexpr int white_pc[7] = { 0, 2, 4, 5, 7, 9, 11 };
/** Black key offsets (in units of the black key width) from a boundary. */
float black_shift(int pc) {
	switch (pc) {
	case 1:	 return -0.2f;
	case 3:	 return 0.2f;
	case 6:	 return -0.25f;
	case 10: return 0.25f;
	default: return 0.f;
	}
}
constexpr float black_w = 0.6f;
constexpr float black_h = 0.62f;
} // namespace

float knob_angle(float v) { return knob_start + knob_sweep * clamp01(v); }

int step_index(float v, int steps) {
	if (steps < 2) return 0;
	const int i = static_cast<int>(std::lround(clamp01(v) * (steps - 1)));
	return std::max(0, std::min(steps - 1, i));
}

float step_value(int i, int steps) {
	if (steps < 2) return 0.f;
	return static_cast<float>(std::max(0, std::min(steps - 1, i))) /
		   static_cast<float>(steps - 1);
}

rect_t selector_segment(const control_t& c, int steps, int i) {
	const int n = std::max(1, steps);
	const float f = static_cast<float>(i), fn = static_cast<float>(n);
	if (c.vertical)
		return { c.bounds.x, c.bounds.y + c.bounds.h * f / fn, c.bounds.w,
			c.bounds.h / fn };
	return { c.bounds.x + c.bounds.w * f / fn, c.bounds.y, c.bounds.w / fn,
		c.bounds.h };
}

rect_t grid_cell(const control_t& c, int row, int col) {
	const float cw = c.bounds.w / static_cast<float>(std::max(1, c.cols));
	const float rh = c.bounds.h / static_cast<float>(std::max(1, c.rows));
	return { c.bounds.x + cw * static_cast<float>(col),
		c.bounds.y + rh * static_cast<float>(row), cw, rh };
}

int keyboard_keys(const control_t& c, key_t* out, int max) {
	const int nw = std::max(0, c.num_white);
	const float ww = nw ? c.bounds.w / static_cast<float>(nw) : 0.f;
	int start = 0; // index of the first white key in the C scale
	for (int k = 0; k < 7; ++k)
		if (white_pc[k] == ((c.first_note % 12) + 12) % 12) start = k;
	int count = 0;
	auto push = [&](const key_t& k) {
		if (out && count < max) out[count] = k;
		++count;
	};
	// Note of white key `i`.
	auto white_note = [&](int i) {
		const int k = start + i;
		return c.first_note - white_pc[start] + (k / 7) * 12 + white_pc[k % 7];
	};
	for (int i = 0; i < nw; ++i)
		push({ { c.bounds.x + ww * static_cast<float>(i), c.bounds.y, ww,
				   c.bounds.h },
			white_note(i), false });
	const float bw = ww * black_w;
	for (int i = 0; i + 1 < nw; ++i) {
		const int note = white_note(i);
		const int pc = ((note % 12) + 12) % 12;
		// A black key sits above the boundary after white keys of a whole step.
		const int gap = white_note(i + 1) - note;
		if (gap != 2) continue;
		const float cx = c.bounds.x + ww * static_cast<float>(i + 1) +
						 black_shift(pc + 1) * bw;
		push({ { cx - bw * 0.5f, c.bounds.y, bw, c.bounds.h * black_h },
			note + 1, true });
	}
	return count;
}

int keyboard_note_at(const control_t& c, float x, float y, float* velocity) {
	if (!c.bounds.contains(x, y)) return -1;
	key_t keys[128];
	const int n = std::min(128, keyboard_keys(c, keys, 128));
	int best = -1;
	for (int pass = 0; pass < 2 && best < 0; ++pass)
		for (int i = 0; i < n; ++i)
			if (keys[i].black == (pass == 0) && keys[i].r.contains(x, y)) {
				best = i;
				break;
			}
	if (best < 0) return -1;
	if (velocity) {
		const float t = clamp01((y - keys[best].r.y) / keys[best].r.h);
		*velocity = 0.3f + 0.7f * t;
	}
	return keys[best].note;
}

void keyboard(canvas_t& cv, const control_t& c, const editor_state_t& s,
	rgb_t white_c, rgb_t black_c, rgb_t down, rgb_t outline) {
	key_t keys[128];
	const int n = std::min(128, keyboard_keys(c, keys, 128));
	cv.clip(c.bounds.x, c.bounds.y, c.bounds.w, c.bounds.h);
	for (int i = 0; i < n; ++i) {
		const key_t& k = keys[i];
		if (k.black) continue;
		const bool dn = s.key_down(k.note);
		// Drawn taller than the area so only the bottom corners are round.
		cv.rrect(k.r.x + 0.5f, k.r.y - 4.f, k.r.w - 1.f, k.r.h + 3.5f, 2.5f,
			dn ? down : white_c);
		cv.rect(k.r.x + 0.5f, k.r.y + k.r.h - 7.f, k.r.w - 1.f, 7.f, black,
			dn ? 0.f : 0.07f);
	}
	for (int i = 0; i < n; ++i) {
		const key_t& k = keys[i];
		if (k.black) continue;
		// Gap line on the left edge of every white key but the first.
		if (k.r.x > c.bounds.x + 0.5f)
			cv.rect(k.r.x - 0.25f, k.r.y, 0.5f, k.r.h, outline, 0.9f);
	}
	for (int i = 0; i < n; ++i) {
		const key_t& k = keys[i];
		if (!k.black) continue;
		const bool dn = s.key_down(k.note);
		cv.rrect(k.r.x - 0.5f, k.r.y - 4.f, k.r.w + 1.f, k.r.h + 4.5f, 3.f,
			outline, 0.9f);
		cv.rrect(
			k.r.x, k.r.y - 4.f, k.r.w, k.r.h + 3.5f, 2.5f, dn ? down : black_c);
		if (!dn)
			cv.rect(k.r.x + 1.f, k.r.y, k.r.w - 2.f, k.r.h - 7.f, white, 0.06f);
	}
	cv.rrect_outline(c.bounds.x, c.bounds.y - 4.f, c.bounds.w, c.bounds.h + 4.f,
		1.f, 0.75f, outline, 0.8f);
	cv.clip_reset();
}

void screw(canvas_t& cv, float cx, float cy, float r, rgb_t body, rgb_t slot,
	float angle) {
	cv.disc_soft(cx, cy + r * 0.25f, r, r * 0.35f, black, 0.35f);
	cv.disc_gradient(
		cx, cy, r, mix(body, white, 0.35f), mix(body, black, 0.35f));
	cv.ring(cx, cy, r - 0.4f, 0.8f, black, 0.35f);
	const float ca = std::cos(angle), sa = std::sin(angle);
	cv.line(cx - ca * r * 0.7f, cy - sa * r * 0.7f, cx + ca * r * 0.7f,
		cy + sa * r * 0.7f, std::max(1.f, r * 0.28f), slot, 1.f);
}

void led(canvas_t& cv, float cx, float cy, float r, rgb_t c, bool on) {
	if (on) cv.disc_soft(cx, cy, r * 1.6f, r * 1.3f, c, 0.45f);
	cv.disc(cx, cy, r + 0.8f, black, 0.5f);
	cv.disc_gradient(cx, cy, r, on ? mix(c, white, 0.45f) : mix(c, black, 0.5f),
		on ? c : mix(c, black, 0.8f));
	cv.disc(cx - r * 0.3f, cy - r * 0.35f, r * 0.28f, white, on ? 0.7f : 0.25f);
}

namespace {
constexpr float margin = 24.f;
constexpr float knob_y = 166.f;
constexpr float body_r = 28.f;
constexpr float track_r = 37.f;
} // namespace

classic_skin_t::classic_skin_t(const char* title, const char* subtitle,
	const theme_t& theme, int num_knobs)
	: title_(title), subtitle_(subtitle), theme_(theme),
	  n_(std::max(0, std::min(4, num_knobs))), controls_{} {
	const float slot = (480.f - 2.f * margin) / static_cast<float>(n_ ? n_ : 1);
	const float half = std::min(slot * 0.5f, 48.f);
	for (int i = 0; i < n_; ++i) {
		const float cx = margin + slot * (static_cast<float>(i) + 0.5f);
		controls_[i] = { control_kind_t::knob, i,
			{ cx - half, 92.f, half * 2.f, 144.f } };
	}
}

void classic_skin_t::draw(canvas_t& c, const editor_state_t& s) const {
	const theme_t& t = theme_;
	const float W = static_cast<float>(width()),
				H = static_cast<float>(height());

	c.gradient_v(0, 0, W, H, t.bg_top, t.bg_bottom);
	// Faint inset frame.
	c.rect(0, 0, W, 1, mix(t.bg_top, t.accent_dim, 0.5f), 0.5f);
	c.rect(0, H - 1, W, 1, black, 0.5f);

	// Wordmark with a soft glow, then subtitle and the accent rule.
	const float tx = margin, ty = 18.f;
	const float size = 35.f, track = 5.f;
	c.text_glow(tx, ty, title_, font_t::pixel, size, t.accent, 6.f, 0.55f,
		align_t::left, track);
	c.text(tx, ty + 2.f, title_, font_t::pixel, size, black, align_t::left,
		track, 0.45f);
	c.text_gradient(tx, ty, title_, font_t::pixel, size,
		mix(t.accent, white, 0.35f), t.accent, align_t::left, track);
	c.text(tx + 1.f, 63.f, subtitle_, font_t::pixel, 14.f, t.text_dim,
		align_t::left, 3.f);

	const float rule_x1 = W - tx;
	for (float x = tx; x < rule_x1; x += 0.5f) {
		const float f = (x - tx) / (rule_x1 - tx);
		c.rect(x, 89.f, 0.5f, 1.f, t.accent, 0.75f * (1.f - f) + 0.08f);
	}
	c.rect(tx, 90.f, rule_x1 - tx, 1.f, black, 0.35f);

	for (int i = 0; i < n_; ++i) {
		const rect_t& b = controls_[i].bounds;
		const float cx = b.x + b.w * 0.5f, cy = knob_y;
		const float v = clamp01(s.value(i));
		const bool lit = (i == s.hover() || i == s.active());
		const float a0 = knob_start, a1 = knob_start + knob_sweep;
		const float av = knob_angle(v);

		c.disc_soft(cx, cy + 5.f, body_r, 8.f, black, 0.6f);
		c.arc(cx, cy, track_r, 4.f, a0, a1, t.accent_dim, lit ? 0.7f : 0.5f);
		if (v > 0.002f) {
			c.arc(cx, cy, track_r, 9.f, a0, av, t.accent, lit ? 0.22f : 0.12f);
			c.arc(cx, cy, track_r, 4.f, a0, av, t.accent, 1.f);
		}
		c.disc_gradient(cx, cy, body_r,
			mix(t.panel, white, lit ? 0.22f : 0.14f),
			mix(t.panel, black, 0.45f));
		c.ring(cx, cy, body_r - 0.5f, 1.f, lit ? t.accent : t.accent_dim,
			lit ? 0.7f : 0.8f);
		c.disc_gradient(cx, cy, 22.f, mix(t.panel, black, 0.4f),
			mix(t.panel, white, 0.05f));
		c.arc(cx, cy, 25.f, 1.f, 215.f * pi / 180.f, 325.f * pi / 180.f, white,
			0.14f);
		const float ca = std::cos(av), sa = std::sin(av);
		c.line(cx + ca * 9.f, cy + sa * 9.f, cx + ca * 18.f, cy + sa * 18.f,
			3.f, t.accent, 1.f);

		c.text(cx, 104.f, s.param(i).label, font_t::pixel, 14.f, t.text,
			align_t::center, 1.f);
		char buf[48] = {};
		s.value_text(i, buf, sizeof buf);
		c.text(
			cx, 216.f, buf, font_t::pixel, 14.f, t.text_dim, align_t::center);
	}
}

} // namespace rvx::ui::widgets
