/**
 * @file skin.cpp
 * @brief Tremble's editor skin: the top panel of a vintage guitar amp with
 * tolex, grille cloth, a brushed-silver control strip, chrome-skirted knobs,
 * a pilot lamp and a small window showing one period of the LFO.
 */
#include <cmath>
#include <cstdio>

#include "rvx/canvas.h"
#include "rvx/ui.h"
#include "rvx/widgets.h"

namespace rvx::tremble {

using namespace rvx::ui;

static void fmt_rate(float n, char* out, std::size_t size) {
	std::snprintf(out, size, "%.2f Hz", 0.1 + 19.9 * n);
}
static void fmt_percent(float n, char* out, std::size_t size) {
	std::snprintf(out, size, "%.0f %%", 100.0 * n);
}

static const param_desc_t params[3] = {
	{ "RATE", 0.19598f, 0, nullptr, fmt_rate },
	{ "DEPTH", 0.6f, 0, nullptr, fmt_percent },
	{ "SHAPE", 0.f, 0, nullptr, fmt_percent },
};

namespace {

constexpr rgb_t tolex = 0x1c1a19;
constexpr rgb_t oxblood = 0x4a1717;
constexpr rgb_t wheat = 0xb99d63;
constexpr rgb_t cream = 0xefe3c2;
constexpr rgb_t ink = 0x2a2724;
constexpr rgb_t silver = 0xc3c6c8;
constexpr rgb_t chrome = 0xe3e5e6;

constexpr float knob_cx[3] = { 78.f, 200.f, 322.f };
constexpr float knob_cy = 226.f;
constexpr float skirt_r = 34.f;

class skin_impl_t : public skin_t {
public:
	skin_impl_t() {
		for (int i = 0; i < 3; ++i)
			controls_[i] = { control_kind_t::knob, i,
				{ knob_cx[i] - 42.f, knob_cy - 42.f, 84.f, 84.f } };
	}
	int width() const override { return 520; }
	int height() const override { return 300; }
	int num_controls() const override { return 3; }
	const control_t& control(int i) const override { return controls_[i]; }

	void draw(canvas_t& c, const editor_state_t& s) const override {
		background(c);
		grille(c);
		strip(c);
		for (int i = 0; i < 3; ++i)
			knob(c, s, i);
		scope(c, s);
		lamp(c);
	}

private:
	control_t controls_[3];

	static void background(canvas_t& c) {
		c.fill(tolex);
		c.noise(0, 0, 520, 300, 0xffffff, 0.07f, 3);
		c.noise(0, 0, 520, 300, 0x000000, 0.25f, 11);
		// cream piping around the cabinet edge
		c.rrect_outline(5, 5, 510, 290, 5, 1.5f, cream, 0.75f);
	}

	static void grille(canvas_t& c) {
		const float x = 16, y = 16, w = 488, h = 100;
		c.rrect(x - 3, y - 3, w + 6, h + 6, 4, 0x0c0b0b);
		c.rect(x, y, w, h, oxblood);
		c.weave(x, y, w, h, 3.f, wheat, 0.55f);
		c.weave(x, y, w, h, 6.f, 0xffffff, 0.06f);
		// logo plate
		const float px = 36, py = 30, pw = 250, ph = 72;
		c.rrect(px + 2, py + 3, pw, ph, 6, 0x000000, 0.45f);
		c.rrect(px, py, pw, ph, 6, cream);
		c.rrect_outline(px + 4, py + 4, pw - 8, ph - 8, 4, 1.f, 0x7a1c1c, 0.9f);
		c.text(px + pw / 2, py + 14, "Tremble", font_t::line, 30, 0x7a1c1c,
			align_t::center, 3.f);
		c.text(px + pw / 2, py + 54, "OPTICAL TREMOLO", font_t::line, 5, ink,
			align_t::center, 3.2f, 0.8f);
		// model badge
		c.text(488, 98, "MODEL  CLAP-1", font_t::line, 5, cream, align_t::right,
			2.4f, 0.8f);
		c.line(330, 52, 488, 52, 1.f, cream, 0.5f);
		c.text(488, 40, "VIBRATO CHANNEL", font_t::line, 6, cream,
			align_t::right, 2.4f, 0.9f);
		c.text(488, 64, "VOLUME SWELL", font_t::line, 6, wheat, align_t::right,
			2.4f, 0.8f);
	}

	static void strip(canvas_t& c) {
		const float x = 10, y = 126, w = 500, h = 164;
		c.rrect(x, y + 2, w, h, 4, 0x000000, 0.5f);
		c.rrect(x, y, w, h, 4, silver);
		// brushed hairlines
		for (int i = 0; i < 82; ++i) {
			float yy = y + 2.f + i * 2.f;
			float k = (float)((i * 37) % 11) / 11.f;
			c.rect(x + 2, yy, w - 4, 0.6f, k > 0.5f ? 0xffffff : 0x6c7072,
				0.10f + 0.08f * k);
		}
		c.rrect_outline(x, y, w, h, 4, 1.f, 0x8b8f91);
		const float sx[4] = { x + 9, x + w - 9, x + 9, x + w - 9 };
		const float sy[4] = { y + 9, y + 9, y + h - 9, y + h - 9 };
		for (int i = 0; i < 4; ++i)
			widgets::screw(
				c, sx[i], sy[i], 3.5f, 0x9ea2a4, 0x474a4c, 0.4f + 0.9f * i);
	}

	static void knob(canvas_t& c, const editor_state_t& s, int i) {
		const float cx = knob_cx[i], cy = knob_cy;
		const float v = s.value(i);
		const bool hot = s.hover() == i || s.active() == i;
		char text[32];
		s.value_text(i, text, sizeof(text));

		c.text(cx, 138, s.param(i).label, font_t::line, 9, ink, align_t::center,
			3.f, 0.95f);
		c.text(cx, 153, text, font_t::line, 6, 0x5a5d5f, align_t::center, 1.2f);

		// numbered scale 1..10 printed on the strip
		for (int n = 0; n < 10; ++n) {
			float a = widgets::knob_angle(n / 9.f);
			float ca = std::cos(a), sa = std::sin(a);
			c.line(cx + ca * 38.f, cy + sa * 38.f, cx + ca * 42.f,
				cy + sa * 42.f, 1.1f, ink);
			char d[4];
			std::snprintf(d, sizeof(d), "%d", n + 1);
			float tx = cx + ca * 50.f, ty = cy + sa * 50.f;
			c.text(tx, ty - 3.f, d, font_t::line, 6, ink, align_t::center);
		}

		// chrome skirt
		c.disc_soft(cx + 1.5f, cy + 3.f, skirt_r + 1.f, 2.5f, 0x000000, 0.35f);
		c.disc(cx, cy, skirt_r, 0x7b7f82);
		c.disc(cx, cy, skirt_r - 1.2f, chrome);
		for (int k = 0; k < 36; ++k) { // knurled rim
			float a = k * 0.174533f;
			c.line(cx + std::cos(a) * (skirt_r - 4.f),
				cy + std::sin(a) * (skirt_r - 4.f),
				cx + std::cos(a) * (skirt_r - 1.8f),
				cy + std::sin(a) * (skirt_r - 1.8f), 0.9f, 0x8d9194, 0.8f);
		}
		c.ring(cx, cy, skirt_r - 7.5f, 0.8f, 0x9a9ea0);
		// black cap
		c.disc(cx, cy, 22.5f, 0x050505);
		c.disc(cx, cy, 21.5f, hot ? 0x2a2a2a : 0x1b1b1b);
		c.ring(cx, cy, 14.f, 0.7f, 0x3c3c3c);
		c.disc(cx - 7.f, cy - 8.f, 4.5f, 0xffffff, 0.06f);
		// white pointer
		float a = widgets::knob_angle(v);
		c.line(cx + std::cos(a) * 7.f, cy + std::sin(a) * 7.f,
			cx + std::cos(a) * 20.f, cy + std::sin(a) * 20.f, 2.4f, 0xfafafa);
		// pointer repeated as a pip on the skirt
		c.disc(cx + std::cos(a) * (skirt_r - 4.5f),
			cy + std::sin(a) * (skirt_r - 4.5f), 1.6f, 0xb02a2a);
	}

	static float lfo(float t, float shape) {
		float sine = std::sin(6.2831853f * t);
		float sq = std::tanh(8.f * sine) / std::tanh(8.f);
		return sine + shape * (sq - sine);
	}

	static void scope(canvas_t& c, const editor_state_t& s) {
		const float x = 392, y = 146, w = 108, h = 78;
		const float depth = s.value(1), shape = s.value(2);
		c.rrect(x - 4, y - 4, w + 8, h + 8, 5, 0x77797b);
		c.rrect(x - 3, y - 3, w + 6, h + 6, 4, 0xe9ebec);
		c.rect(x, y, w, h, 0x0b0e0d);
		// graticule
		for (int i = 1; i < 4; ++i)
			c.rect(x, y + h * i / 4.f, w, 0.6f, 0x7fd3a0, 0.12f);
		for (int i = 1; i < 6; ++i)
			c.rect(x + w * i / 6.f, y, 0.6f, h, 0x7fd3a0, 0.12f);
		float pts[2 * 65];
		const float top = y + 10, bot = y + h - 10;
		for (int i = 0; i <= 64; ++i) {
			float t = i / 64.f;
			float gain = 1.f - depth * (0.5f - 0.5f * lfo(t, shape));
			pts[2 * i] = x + 6 + (w - 12) * t;
			pts[2 * i + 1] = bot - (bot - top) * gain;
		}
		c.clip(x, y, w, h);
		c.polyline(pts, 65, 3.4f, 0xffffff, 0.12f);
		c.polyline(pts, 65, 1.6f, 0xffffff);
		c.clip_reset();
		c.text(x + w / 2, y + h + 12, "LFO", font_t::line, 6, ink,
			align_t::center, 3.f);
	}

	static void lamp(canvas_t& c) {
		const float cx = 446, cy = 262;
		c.text(
			cx, cy + 12, "PILOT", font_t::line, 5, ink, align_t::center, 2.f);
		c.disc(cx, cy, 10.5f, 0x6e7173);
		c.disc(cx, cy, 9.2f, 0xdcdedf);
		widgets::led(c, cx, cy, 7.f, 0xe5262a, true);
		c.disc(cx - 2.5f, cy - 2.8f, 2.f, 0xffffff, 0.55f);
	}
};

const skin_impl_t skin_instance;

} // namespace

} // namespace rvx::tremble

RVX_EDITOR_SPEC(tremble, rvx::tremble::params, 3, rvx::tremble::skin_instance)
