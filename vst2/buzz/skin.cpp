/**
 * @file skin.cpp
 * @brief Buzz editor: a vintage test-equipment panel. Enamel front panel with
 * rack ears, a green-phosphor display plotting the filtered noise spectrum,
 * two chunky key switches and four index knobs with printed scales.
 */
#include "buzz_params.h"

#include "rvx/canvas.h"
#include "rvx/ui.h"
#include "rvx/widgets.h"

#include <cmath>
#include <cstdio>

namespace rvx::buzz {

namespace {

using namespace rvx::ui;

constexpr rgb_t enamel = 0xCFC6B2;
constexpr rgb_t ink = 0x1C1B18;
constexpr rgb_t phosphor = 0x5CFF8A;
constexpr rgb_t crt_bg = 0x07140B;

void format_cutoff(float v, char* out, std::size_t n) {
	float hz = cutoff_hz(v);
	if (hz < 1000.f) std::snprintf(out, n, "%.0f Hz", hz);
	else
		std::snprintf(out, n, "%.2f kHz", hz / 1000.f);
}
void format_res(float v, char* out, std::size_t n) {
	std::snprintf(out, n, "Q %.1f", 1.f / damping(v));
}
void format_track(float v, char* out, std::size_t n) {
	std::snprintf(out, n, "%.0f %%", v * 100.f);
}
void format_release(float v, char* out, std::size_t n) {
	float s = release_s(v);
	if (s < 1.f) std::snprintf(out, n, "%.0f ms", s * 1000.f);
	else
		std::snprintf(out, n, "%.2f s", s);
}

const char* const noise_options[3] = { "White", "Pink", "Brown" };
const char* const filter_options[3] = { "LP", "BP", "HP" };

const param_desc_t params[num_params] = {
	{ "NOISE", 0.5f, 3, noise_options, nullptr },
	{ "FILTER", 0.f, 3, filter_options, nullptr },
	{ "CUTOFF", 0.5f, 0, nullptr, format_cutoff },
	{ "RES", 0.35f, 0, nullptr, format_res },
	{ "TRACK", 0.5f, 0, nullptr, format_track },
	{ "RELEASE", 0.35f, 0, nullptr, format_release },
};

// Layout.
constexpr float crt_x = 56.f, crt_y = 30.f, crt_w = 262.f, crt_h = 160.f;
constexpr float sel_x = 346.f, sel_w = 168.f, sel_h = 30.f;
constexpr float noise_y = 78.f, filter_y = 144.f;
constexpr float knob_cx[4] = { 108.f, 226.f, 344.f, 462.f };
constexpr float knob_cy = 242.f, knob_r = 19.f;

/** Magnitude of the unity-peak analogue SVF at w = f / fc. */
float response(int mode, float w, float k) {
	float re = 1.f - w * w, im = k * w;
	float den = std::sqrt(re * re + im * im);
	if (mode == filter_lp) return 1.f / den;
	if (mode == filter_bp) return k * w / den;
	return w * w / den;
}

/** Spectral tilt of the noise colour in dB at f, 0 dB at 1 kHz. */
float tilt_db(int kind, float f) {
	float oct = std::log2(f / 1000.f);
	return kind == noise_white ? 0.f : (kind == noise_pink ? -3.f : -6.f) * oct;
}

void engraved(canvas_t& c, float x, float y, const char* t, float size,
	align_t al = align_t::left, float tracking = 1.2f) {
	c.text(x + 0.6f, y + 0.8f, t, font_t::line, size, 0xFFFFFF, al, tracking,
		0.55f);
	c.text(x, y, t, font_t::line, size, ink, al, tracking);
}

void rack_ear(canvas_t& c, float x, float w, float h) {
	c.rect(x, 0, w, h, 0xA8A190);
	c.noise(x, 0, w, h, 0x000000, 0.10f, 5);
	c.rect(x + (x < 100.f ? w - 1.5f : 0.f), 0, 1.5f, h, 0x6B6658);
	for (int i = 0; i < 2; i++) {
		float cy = i ? h - 30.f : 30.f;
		float cx = x + w / 2;
		c.rrect(cx - 4.f, cy - 9.f, 8.f, 18.f, 4.f, 0x3A372F); // mounting slot
		c.rrect(cx - 3.f, cy - 8.f, 6.f, 16.f, 3.f, 0x22211D);
		widgets::screw(
			c, cx, cy + (i ? -28.f : 28.f), 5.5f, 0xB8B4A8, 0x4A473E, 0.8f + i);
	}
}

void crt_window(canvas_t& c, const editor_state_t& s) {
	const float x = crt_x, y = crt_y, w = crt_w, h = crt_h;
	// Bezel.
	c.rrect(x - 7.f, y - 7.f, w + 14.f, h + 14.f, 12.f, 0x2B2A26);
	c.rrect_outline(
		x - 7.f, y - 7.f, w + 14.f, h + 14.f, 12.f, 1.5f, 0xFFFFFF, 0.35f);
	c.rrect(x - 3.f, y - 3.f, w + 6.f, h + 6.f, 9.f, 0x0C0C0A);
	const float sx = x + 4.f, sy = y + 4.f, sw = w - 8.f, sh = h - 8.f - 16.f;
	c.rrect(x, y, w, h, 7.f, crt_bg);

	c.clip(sx, sy, sw, sh);
	// Graticule.
	for (int i = 1; i < 8; i++)
		c.line(sx + sw * i / 8.f, sy, sx + sw * i / 8.f, sy + sh, 1.f, phosphor,
			0.07f);
	for (int i = 1; i < 6; i++)
		c.line(sx, sy + sh * i / 6.f, sx + sw, sy + sh * i / 6.f, 1.f, phosphor,
			0.07f);
	// Decade lines at 100 Hz, 1 kHz and 10 kHz (axis: 20 Hz..20 kHz).
	const float decade[3] = { 100.f, 1000.f, 10000.f };
	for (float f : decade) {
		float px = sx + sw * std::log10(f / 20.f) / 3.f;
		c.line(px, sy, px, sy + sh, 1.f, phosphor, 0.16f);
	}

	const int kind = option_of(s.value(p_noise), 3);
	const int mode = option_of(s.value(p_filter), 3);
	const float fc = cutoff_hz(s.value(p_cutoff));
	const float k = damping(s.value(p_res));
	// Plot: dB range -54..+18 around the 1 kHz noise reference at -8 dB.
	constexpr int n = 130;
	float floor_xy[n * 2], out_xy[n * 2];
	auto ypos = [&](float db) {
		float t = (db + 54.f) / 72.f;
		return sy + sh * (1.f - (t < -0.1f ? -0.1f : (t > 1.1f ? 1.1f : t)));
	};
	for (int i = 0; i < n; i++) {
		float u = (float)i / (float)(n - 1);
		float f = 20.f * std::pow(1000.f, u);
		float floor_db = tilt_db(kind, f) - 6.f;
		float r = response(mode, f / fc, k);
		float out_db = floor_db + 20.f * std::log10(r + 1e-6f);
		floor_xy[2 * i] = out_xy[2 * i] = sx + sw * u;
		floor_xy[2 * i + 1] = ypos(floor_db);
		out_xy[2 * i + 1] = ypos(out_db);
	}
	// Faint area under the trace, then the traces.
	for (int i = 0; i < n; i += 1)
		c.line(out_xy[2 * i], out_xy[2 * i + 1], out_xy[2 * i], sy + sh, 1.6f,
			phosphor, 0.10f);
	c.polyline(floor_xy, n, 1.f, phosphor, 0.35f);
	c.polyline(out_xy, n, 3.5f, phosphor, 0.14f);
	c.polyline(out_xy, n, 1.4f, phosphor, 1.f);
	// Cutoff marker.
	float cxp = sx + sw * std::log10(fc / 20.f) / 3.f;
	c.line(cxp, sy + sh - 6.f, cxp, sy + sh, 1.5f, phosphor, 0.9f);
	c.clip_reset();

	// Readout line under the plot.
	char val[48], line[96];
	int hot = s.active() >= 0 ? s.active() : s.hover();
	const float ty = sy + sh + 5.f;
	if (hot >= 0 && hot < num_params) {
		s.value_text(hot, val, sizeof(val));
		std::snprintf(line, sizeof(line), "%s  %s", params[hot].label, val);
	} else {
		s.value_text(p_cutoff, val, sizeof(val));
		std::snprintf(line, sizeof(line), "%s %s  FC %s", noise_options[kind],
			filter_options[mode], val);
	}
	for (char* p = line; *p; p++)
		if (*p >= 'a' && *p <= 'z') *p = (char)(*p - 32);
	c.text_glow(sx + 4.f, ty, line, font_t::line, 6.5f, phosphor, 3.f, 0.5f,
		align_t::left, 1.f);
	c.text(
		sx + 4.f, ty, line, font_t::line, 6.5f, phosphor, align_t::left, 1.f);
	c.text(sx + sw - 4.f, ty, "20-20K HZ", font_t::line, 5.f, phosphor,
		align_t::right, 1.f, 0.55f);
	// Glass: a faint sheen across the top, kept flat.
	c.rect(sx, sy, sw, 2.f, 0xFFFFFF, 0.04f);
}

/** A key switch bank: a trough with one pressed key lit. */
void key_bank(canvas_t& c, const control_t& ctl, int steps,
	const char* const* names, int sel) {
	const rect_t b = ctl.bounds;
	c.rrect(b.x - 3.f, b.y - 3.f, b.w + 6.f, b.h + 6.f, 5.f, 0x2A2924);
	c.rrect(b.x - 2.f, b.y - 2.f, b.w + 4.f, b.h + 4.f, 4.f, 0x14130F);
	for (int i = 0; i < steps; i++) {
		rect_t r = widgets::selector_segment(ctl, steps, i);
		const float x = r.x + 1.5f, y = r.y + 1.5f, w = r.w - 3.f,
					h = r.h - 3.f;
		const bool on = i == sel;
		if (on) {
			c.rrect(x, y + 3.f, w, h - 3.f, 3.f, 0x0B0B09); // pressed in
			c.rrect(x + 1.f, y + 3.5f, w - 2.f, h - 4.5f, 2.5f, 0x2B2A25);
			c.text(x + w / 2, y + h / 2 - 1.f, names[i], font_t::line, 7.f,
				0xF1E9D2, align_t::center, 1.2f);
			c.disc(x + w / 2, y + 6.5f, 1.6f, phosphor);
			c.disc_soft(x + w / 2, y + 6.5f, 3.f, 2.f, phosphor, 0.35f);
		} else {
			c.rrect(x, y + 2.f, w, h - 1.f, 3.f, 0x6F6A5C); // key side
			c.rrect(x, y, w, h - 3.f, 3.f, 0xD6CDB8);		// cap
			c.rect(x + 3.f, y + 1.f, w - 6.f, 1.f, 0xFFFFFF, 0.5f);
			c.text(x + w / 2, y + h / 2 - 5.f, names[i], font_t::line, 7.f, ink,
				align_t::center, 1.2f);
		}
	}
}

void knob(canvas_t& c, float cx, float cy, float r, float v, bool hot) {
	static const char* const zero_ten[2] = { "0", "10" };
	// Printed scale: 11 ticks, majors at the ends and the middle.
	for (int i = 0; i <= 10; i++) {
		float a = widgets::knob_angle(i / 10.f);
		bool major = i % 5 == 0;
		float r0 = r + 5.f, r1 = r + (major ? 12.f : 9.f);
		c.line(cx + std::cos(a) * r0, cy + std::sin(a) * r0,
			cx + std::cos(a) * r1, cy + std::sin(a) * r1, major ? 1.4f : 1.f,
			ink);
	}
	for (const char* d : zero_ten) {
		bool hi = d[1] != 0;
		float a = widgets::knob_angle(hi ? 1.f : 0.f);
		c.text(cx + std::cos(a) * (r + 19.f),
			cy + std::sin(a) * (r + 19.f) - 3.f, d, font_t::line, 5.f, ink,
			align_t::center, 0.5f);
	}
	c.disc_soft(cx + 1.5f, cy + 2.5f, r + 1.f, 2.5f, 0x2A261C, 0.45f);
	c.disc(cx, cy, r + 1.5f, 0x0A0A09);
	c.disc(cx, cy, r, hot ? 0x2B2A27 : 0x1D1C1A);
	c.ring(cx, cy, r - 3.5f, 1.f, 0x3C3A36, 0.9f);
	c.disc(cx, cy, r - 7.f, 0x242321);
	float a = widgets::knob_angle(v);
	c.line(cx + std::cos(a) * 4.f, cy + std::sin(a) * 4.f,
		cx + std::cos(a) * (r - 1.5f), cy + std::sin(a) * (r - 1.5f), 2.2f,
		0xF4F0E4);
}

class buzz_skin_t : public skin_t {
public:
	buzz_skin_t() {
		ctl_[0] = { control_kind_t::selector, p_noise,
			{ sel_x, noise_y, sel_w, sel_h } };
		ctl_[1] = { control_kind_t::selector, p_filter,
			{ sel_x, filter_y, sel_w, sel_h } };
		for (int i = 0; i < 4; i++)
			ctl_[2 + i] = { control_kind_t::knob, p_cutoff + i,
				{ knob_cx[i] - 34.f, knob_cy - 34.f, 68.f, 68.f } };
	}
	int width() const override { return 560; }
	int height() const override { return 300; }
	int num_controls() const override { return 6; }
	const control_t& control(int i) const override { return ctl_[i]; }

	void draw(canvas_t& c, const editor_state_t& s) const override {
		const float w = 560.f, h = 300.f;
		// Enamel panel.
		c.fill(enamel);
		c.noise(0, 0, w, h, 0x000000, 0.07f, 21);
		c.noise(0, 0, w, h, 0xFFFFFF, 0.09f, 8);
		rack_ear(c, 0, 28.f, h);
		rack_ear(c, w - 28.f, 28.f, h);
		c.rect(0, 0, w, 2.f, 0xFFFFFF, 0.35f);
		c.rect(0, h - 2.f, w, 2.f, 0x000000, 0.18f);

		crt_window(c, s);

		// Title block and output jacks.
		engraved(c, sel_x, 22.f, "BUZZ", 17.f, align_t::left, 3.f);
		engraved(c, sel_x, 47.f, "NOISE VOICE UNIT  MODEL B-8", 5.f,
			align_t::left, 1.1f);
		for (int i = 0; i < 2; i++) {
			float jx = 478.f + 26.f * i, jy = 34.f;
			c.disc(jx, jy, 8.f, 0x3A372F);
			c.disc(jx, jy, 6.f, 0xB9B5A8);
			c.disc(jx, jy, 3.f, 0x1A1915);
			engraved(
				c, jx, jy + 12.f, i ? "R" : "L", 5.f, align_t::center, 0.f);
		}

		// Selector groups, framed like silkscreened boxes.
		struct group_t {
			const char* name;
			float y;
		};
		const group_t groups[2] = { { "NOISE", noise_y },
			{ "FILTER", filter_y } };
		for (const group_t& g : groups) {
			c.rrect_outline(sel_x - 12.f, g.y - 17.f, sel_w + 24.f,
				sel_h + 28.f, 3.f, 1.2f, ink, 0.8f);
			float tw = c.text_width(g.name, font_t::line, 6.f, 1.8f);
			c.rect(sel_x - 2.f, g.y - 22.f, tw + 10.f, 10.f, enamel);
			engraved(
				c, sel_x + 3.f, g.y - 20.f, g.name, 6.f, align_t::left, 1.8f);
		}
		static const char* const sel_names[2][3] = {
			{ "WHITE", "PINK", "BROWN" }, { "LP", "BP", "HP" }
		};
		for (int i = 0; i < 2; i++) {
			const control_t& ctl = ctl_[i];
			key_bank(c, ctl, 3, sel_names[i], option_of(s.value(ctl.param), 3));
		}

		// Knob strip.
		c.rect(40.f, 205.f, w - 80.f, 1.2f, ink, 0.5f);
		for (int i = 0; i < 4; i++) {
			int idx = 2 + i;
			bool hot = s.hover() == idx || s.active() == idx;
			knob(c, knob_cx[i], knob_cy, knob_r, s.value(p_cutoff + i), hot);
			engraved(c, knob_cx[i], knob_cy + 40.f, params[p_cutoff + i].label,
				6.5f, align_t::center, 1.6f);
		}
		// Power lamp.
		widgets::led(c, 520.f, 280.f, 3.f, 0x58FF7A, true);
		engraved(c, 510.f, 275.f, "PWR", 5.f, align_t::right, 1.f);
	}

private:
	control_t ctl_[6];
};

const buzz_skin_t skin;

} // namespace

} // namespace rvx::buzz

RVX_EDITOR_SPEC(buzz, rvx::buzz::params, rvx::buzz::num_params, rvx::buzz::skin)
