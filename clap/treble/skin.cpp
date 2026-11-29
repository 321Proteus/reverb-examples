/**
 * @file skin.cpp
 * @brief Treble's editor skin: a minimal, flat, glassy look. Thin ring knobs
 * and a spectrum of the FM sidebands (carrier + k * modulator) computed from
 * the current Ratio, Index and Decay.
 */
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "rvx/canvas.h"
#include "rvx/ui.h"
#include "rvx/widgets.h"

namespace rvx::treble {

using namespace rvx::ui;

static void fmt_ratio(float n, char* out, std::size_t size) {
	std::snprintf(out, size, "%.2f", 0.5 + 7.5 * n);
}
static void fmt_index(float n, char* out, std::size_t size) {
	std::snprintf(out, size, "%.2f", 10.0 * n);
}
static void fmt_decay(float n, char* out, std::size_t size) {
	std::snprintf(out, size, "%.2f s", 0.1 + 4.9 * n);
}

static const param_desc_t params[3] = {
	{ "RATIO", 0.4f, 0, nullptr, fmt_ratio },
	{ "INDEX", 0.2f, 0, nullptr, fmt_index },
	{ "DECAY", 0.2857f, 0, nullptr, fmt_decay },
};

namespace {

constexpr rgb_t bg = 0x0e0e12;
constexpr rgb_t accent = 0xff5fa2;
constexpr rgb_t cool = 0x8ad1ff;
constexpr rgb_t hair = 0x2a2a34;
constexpr rgb_t dim = 0x6e6e7e;
constexpr rgb_t fg = 0xe9e9f2;

constexpr float knob_cx[3] = { 130.f, 260.f, 390.f };
constexpr float knob_cy = 214.f;
constexpr float ring_r = 25.f;

/** Bessel function of the first kind J_k(x), k >= 0, by its power series. */
double bessel_j(int k, double x) {
	const double q = x * x * 0.25;
	double term = 1.0;
	for (int i = 1; i <= k; ++i)
		term *= (x * 0.5) / i;
	double sum = term;
	for (int m = 0; m < 60; ++m) {
		term *= -q / ((m + 1.0) * (m + 1.0 + k));
		sum += term;
	}
	return sum;
}

class skin_impl_t : public skin_t {
public:
	skin_impl_t() {
		for (int i = 0; i < 3; ++i)
			controls_[i] = { control_kind_t::knob, i,
				{ knob_cx[i] - 40.f, knob_cy - 38.f, 80.f, 90.f } };
	}
	int width() const override { return 520; }
	int height() const override { return 280; }
	int num_controls() const override { return 3; }
	const control_t& control(int i) const override { return controls_[i]; }

	void draw(canvas_t& c, const editor_state_t& s) const override {
		c.fill(bg);
		c.rect(24, 40, 472, 0.8f, hair);
		c.disc(30, 22, 3.f, accent);
		c.text(44, 16, "TREBLE", font_t::line, 10, fg, align_t::left, 7.f);
		c.text(496, 18, "FM BELL", font_t::line, 6, dim, align_t::right, 4.f);
		spectrum(c, s);
		c.rect(24, 160, 472, 0.8f, hair);
		for (int i = 0; i < 3; ++i)
			knob(c, s, i);
	}

private:
	control_t controls_[3];

	static void spectrum(canvas_t& c, const editor_state_t& s) {
		const float ratio = 0.5f + 7.5f * s.value(0);
		const float index = 10.f * s.value(1);
		const float decay = s.value(2);
		const float x0 = 36, x1 = 484, base = 138, top = 62;
		const int n = std::min(12, (int)std::ceil(index) + 4);
		const float range = 1.f + n * ratio; // in carrier frequencies

		c.text(24, 48, "SPECTRUM", font_t::line, 5, dim, align_t::left, 3.f);
		c.rect(x0 - 6, base, x1 - x0 + 12, 0.8f, 0x3a3a48);
		for (int i = 0; i <= 8; ++i) // frequency ticks
			c.rect(x0 + (x1 - x0) * i / 8.f, base, 0.8f, 3.f, 0x3a3a48);

		for (int k = -n; k <= n; ++k) {
			double j = bessel_j(std::abs(k), index);
			float amp = (float)std::fabs(j);
			float f = 1.f + k * ratio;
			bool folded = f < 0.f;
			if (folded) f = -f;
			if (f > range || amp < 0.004f) continue;
			float x = x0 + (x1 - x0) * f / range;
			float h = (base - top) * std::min(1.f, amp * 1.6f);
			rgb_t col = (k == 0 || folded) ? cool : accent;
			// stacked strokes: opaque at the foot, fading toward the tip
			const int layers = 10;
			const float a = (0.08f + 0.2f * decay) * (folded ? 0.7f : 1.f);
			for (int g = 0; g < layers; ++g)
				c.rect(x - 0.8f, base - h * (layers - g) / layers, 1.6f,
					h * (layers - g) / layers, col, a);
			c.disc(x, base - h, 1.9f, col, folded ? 0.6f : 1.f);
		}
		char t[40];
		std::snprintf(t, sizeof(t), "%d SIDEBANDS", 2 * n);
		c.text(496, 48, t, font_t::line, 5, dim, align_t::right, 3.f);
		c.text(x0 - 6, base + 8, "0", font_t::line, 5, dim);
		std::snprintf(t, sizeof(t), "%.0f x CARRIER", range);
		c.text(x1 + 6, base + 8, t, font_t::line, 5, dim, align_t::right, 2.f);
	}

	static void knob(canvas_t& c, const editor_state_t& s, int i) {
		const float cx = knob_cx[i], cy = knob_cy;
		const float v = s.value(i);
		const bool hot = s.hover() == i || s.active() == i;
		const float a0 = widgets::knob_start;
		const float a1 = widgets::knob_angle(v);
		char text[32];
		s.value_text(i, text, sizeof(text));

		c.arc(cx, cy, ring_r, 1.f, a0, a0 + widgets::knob_sweep, hair);
		if (v > 0.002f) c.arc(cx, cy, ring_r, 2.4f, a0, a1, accent);
		c.line(cx + std::cos(a1) * (ring_r - 10.f),
			cy + std::sin(a1) * (ring_r - 10.f),
			cx + std::cos(a1) * (ring_r - 4.f),
			cy + std::sin(a1) * (ring_r - 4.f), 1.8f, hot ? fg : accent);
		c.text(cx, cy - 3.5f, text, font_t::line, 7, hot ? fg : 0xc4c4d2,
			align_t::center, 0.8f);
		c.text(cx, cy + 40, s.param(i).label, font_t::line, 6, dim,
			align_t::center, 5.f);
	}
};

const skin_impl_t skin_instance;

} // namespace

} // namespace rvx::treble

RVX_EDITOR_SPEC(treble, rvx::treble::params, 3, rvx::treble::skin_instance)
