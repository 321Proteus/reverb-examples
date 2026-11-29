/**
 * @file skin.cpp
 * @brief Fuzz editor: a flat-painted stompbox seen from above. Hammered
 * orange enclosure, three black chicken-head knobs, a pixel-font wordmark, a
 * red LED and a chrome footswitch.
 */
#include "fuzz_params.h"

#include "rvx/canvas.h"
#include "rvx/ui.h"
#include "rvx/widgets.h"

#include <cmath>
#include <cstdio>

namespace rvx::fuzz {

namespace {

using namespace rvx::ui;

constexpr rgb_t paint = 0xD4602A;
constexpr rgb_t paint_dark = 0xA9440F;
constexpr rgb_t cream = 0xF3E6C8;
constexpr rgb_t ink = 0x141414;

void format_drive(float v, char* out, std::size_t n) {
	std::snprintf(out, n, "%.1f dB", drive_db(v));
}
void format_tone(float v, char* out, std::size_t n) {
	float hz = tone_hz(v);
	if (hz < 1000.f) std::snprintf(out, n, "%.0f Hz", hz);
	else
		std::snprintf(out, n, "%.1f kHz", hz / 1000.f);
}
void format_level(float v, char* out, std::size_t n) {
	std::snprintf(out, n, "%.1f dB", level_db(v));
}

const char* const active_options[2] = { "Off", "On" };

const param_desc_t params[num_params] = {
	{ "DRIVE", 0.5f, 0, nullptr, format_drive },
	{ "TONE", 0.6f, 0, nullptr, format_tone },
	{ "LEVEL", 0.7f, 0, nullptr, format_level },
	{ "ACTIVE", 1.f, 2, active_options, nullptr },
};

constexpr float knob_x[3] = { 62.f, 150.f, 238.f };
constexpr float knob_y = 102.f;
constexpr float knob_r = 25.f;
constexpr float foot_x = 150.f, foot_y = 356.f, foot_r = 31.f;

/** A black chicken-head knob: disc plus a tapered pointer with a white line. */
void chicken_head(canvas_t& c, float cx, float cy, float r, float v, bool hot) {
	const float ang = widgets::knob_angle(v);
	const float dx = std::cos(ang), dy = std::sin(ang);
	const float px = -dy, py = dx;
	const float tip = r + 12.f, wide = r * 0.95f, back = r * 0.30f;
	auto pointer = [&](float ox, float oy, rgb_t col, float a) {
		const float poly[6] = { cx + ox - dx * back + px * wide,
			cy + oy - dy * back + py * wide, cx + ox + dx * tip,
			cy + oy + dy * tip, cx + ox - dx * back - px * wide,
			cy + oy - dy * back - py * wide };
		c.polygon(poly, 3, col, a);
	};
	// Drop shadow cast on the paint.
	c.disc_soft(cx + 2.f, cy + 3.f, r + 1.f, 2.f, 0x3A1204, 0.45f);
	pointer(2.f, 3.f, 0x3A1204, 0.3f);
	// Body and pointer in the same black, so they merge into one casting.
	c.disc(cx, cy, r, hot ? 0x222222 : ink);
	pointer(0.f, 0.f, hot ? 0x222222 : ink, 1.f);
	c.ring(cx, cy, r - 3.f, 1.f, 0x3A3A3A, 0.8f);
	c.disc(cx - 1.f, cy - 1.f, r * 0.45f, 0x1F1F1F);
	c.line(cx + dx * r * 0.2f, cy + dy * r * 0.2f, cx + dx * (tip - 2.5f),
		cy + dy * (tip - 2.5f), 2.2f, 0xFFFFFF);
}

/** Printed scale: dots on the paint around a knob. */
void scale_ticks(canvas_t& c, float cx, float cy, float r) {
	for (int i = 0; i <= 10; i++) {
		float a = widgets::knob_angle(i / 10.f);
		// Just outside the pointer tip (r + 12) and inside half the knob
		// spacing (44), so neighbouring scales don't touch.
		float r0 = r + 14.f, r1 = r + (i % 5 == 0 ? 19.f : 17.f);
		c.line(cx + std::cos(a) * r0, cy + std::sin(a) * r0,
			cx + std::cos(a) * r1, cy + std::sin(a) * r1, 1.3f, cream, 0.9f);
	}
}

void footswitch(canvas_t& c, float cx, float cy, float r, bool pressed) {
	const float dy = pressed ? 2.f : 0.f;
	c.disc_soft(cx + 1.f, cy + 5.f, r + 3.f, 4.f, 0x2A0E03, 0.5f);
	c.disc(cx, cy, r + 3.f, 0x2B2B2B);		// collar
	c.disc(cx, cy, r, 0x7C7C7C);			// base
	c.disc(cx, cy + dy, r - 4.f, 0xD7D7D7); // chrome cap
	c.ring(cx, cy + dy, r - 4.5f, 1.2f, 0xFFFFFF, 0.7f);
	c.disc(cx, cy + dy, r - 11.f, 0xBFBFBF);
	c.arc(cx, cy + dy, r - 8.f, 2.f, 3.6f, 4.9f, 0xFFFFFF, 0.85f);
	c.arc(cx, cy + dy, r - 8.f, 2.f, 0.4f, 1.7f, 0x8E8E8E, 0.8f);
}

class fuzz_skin_t : public skin_t {
public:
	fuzz_skin_t() {
		for (int i = 0; i < 3; i++)
			ctl_[i] = { control_kind_t::knob, i,
				{ knob_x[i] - 36.f, knob_y - 36.f, 72.f, 72.f } };
		ctl_[3] = { control_kind_t::toggle, p_active,
			{ foot_x - 40.f, foot_y - 40.f, 80.f, 80.f } };
	}
	int width() const override { return 300; }
	int height() const override { return 420; }
	int num_controls() const override { return 4; }
	const control_t& control(int i) const override { return ctl_[i]; }

	void draw(canvas_t& c, const editor_state_t& s) const override {
		const float w = 300.f, h = 420.f;
		const bool on = s.value(p_active) > 0.5f;
		// Enclosure: darker rim, bevel, hammered paint.
		c.fill(0x6E2A0A);
		c.rrect(0, 0, w, h, 14.f, paint_dark);
		c.rrect(5.f, 5.f, w - 10.f, h - 10.f, 11.f, paint);
		c.noise(5.f, 5.f, w - 10.f, h - 10.f, 0x000000, 0.20f, 3);
		c.noise(5.f, 5.f, w - 10.f, h - 10.f, 0xFFD2A0, 0.12f, 11);
		c.rrect_outline(
			5.f, 5.f, w - 10.f, h - 10.f, 11.f, 1.5f, 0xE88A55, 0.8f);
		c.rrect_outline(1.f, 1.f, w - 2.f, h - 2.f, 13.f, 2.f, 0x4A1A06, 0.7f);

		for (int i = 0; i < 4; i++) {
			float sx = (i & 1) ? w - 20.f : 20.f;
			float sy = (i & 2) ? h - 20.f : 20.f;
			c.disc_soft(sx + 1.f, sy + 2.f, 7.f, 1.5f, 0x3A1204, 0.4f);
			widgets::screw(c, sx, sy, 6.5f, 0xC9C9C9, 0x555555, 0.5f + i);
		}

		// Knobs with printed scales and labels.
		for (int i = 0; i < 3; i++) {
			bool hot = s.hover() == i || s.active() == i;
			scale_ticks(c, knob_x[i], knob_y, knob_r);
			chicken_head(c, knob_x[i], knob_y, knob_r, s.value(i), hot);
			c.text(knob_x[i], knob_y + knob_r + 24.f, params[i].label,
				font_t::line, 7.f, cream, align_t::center, 1.2f);
		}

		// Value readout of the knob being touched.
		int hot = s.active() >= 0 ? s.active() : s.hover();
		if (hot >= 0 && hot < 3) {
			char buf[48], txt[64];
			s.value_text(hot, buf, sizeof(buf));
			std::snprintf(txt, sizeof(txt), "%s  %s", params[hot].label, buf);
			float tw = c.text_width(txt, font_t::line, 7.f, 1.f);
			c.rrect(150.f - tw / 2 - 10.f, 164.f, tw + 20.f, 18.f, 9.f,
				0x2A0E03, 0.75f);
			c.text(150.f, 169.f, txt, font_t::line, 7.f, cream, align_t::center,
				1.f);
		}

		// Wordmark: chunky pixel letters with an offset shadow.
		c.text(154.f, 196.f, "FUZZ", font_t::pixel, 70.f, 0x7A2C0C,
			align_t::center);
		c.text(
			150.f, 192.f, "FUZZ", font_t::pixel, 70.f, cream, align_t::center);
		c.rect(40.f, 276.f, 220.f, 2.f, cream, 0.85f);
		c.text(150.f, 286.f, "ASYMMETRIC TANH FUZZ", font_t::line, 6.f, cream,
			align_t::center, 1.6f);

		// LED and footswitch.
		widgets::led(c, 150.f, 314.f, 5.5f, on ? 0xFF2A1E : 0x5A0E0A, on);
		c.text(166.f, 311.f, "ACTIVE", font_t::line, 5.f, cream, align_t::left,
			1.2f, 0.9f);
		footswitch(c, foot_x, foot_y, foot_r, !on);
	}

private:
	control_t ctl_[4];
};

const fuzz_skin_t skin;

} // namespace

} // namespace rvx::fuzz

RVX_EDITOR_SPEC(fuzz, rvx::fuzz::params, rvx::fuzz::num_params, rvx::fuzz::skin)
