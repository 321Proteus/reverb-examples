/**
 * @file canvas.cpp
 * @brief The public logical-coordinate canvas: scales every call by the
 * render scale and forwards it to the physical-pixel surface_t.
 */
#include "rvx/canvas.h"

#include "surface.h"

#include <algorithm>
#include <cmath>

namespace rvx::ui {

struct canvas_t::impl_t {
	int w, h, scale;
	float s;
	detail::surface_t surf;
	impl_t(int w_, int h_, int sc)
		: w(w_), h(h_), scale(sc < 1 ? 1 : sc), s(static_cast<float>(scale)),
		  surf(w_ * scale, h_ * scale) {}
};

rgb_t mix(rgb_t a, rgb_t b, float t) { return detail::mix_rgb(a, b, t); }

canvas_t::canvas_t(int w, int h, int scale)
	: m(new impl_t(std::max(0, w), std::max(0, h), scale)) {}

canvas_t::~canvas_t() = default;

int canvas_t::width() const { return m->w; }
int canvas_t::height() const { return m->h; }
int canvas_t::scale() const { return m->scale; }
const std::uint32_t* canvas_t::pixels() const { return m->surf.data(); }
std::uint32_t* canvas_t::pixels() { return m->surf.data(); }

void canvas_t::fill(rgb_t c) { m->surf.fill(c); }

void canvas_t::rect(float x, float y, float w, float h, rgb_t c, float a) {
	const float s = m->s;
	m->surf.rect(x * s, y * s, w * s, h * s, c, a);
}

void canvas_t::rrect(
	float x, float y, float w, float h, float radius, rgb_t c, float a) {
	const float s = m->s;
	m->surf.rrect(x * s, y * s, w * s, h * s, radius * s, c, a);
}

void canvas_t::rrect_outline(float x, float y, float w, float h, float radius,
	float thick, rgb_t c, float a) {
	const float s = m->s;
	m->surf.rrect_outline(
		x * s, y * s, w * s, h * s, radius * s, thick * s, c, a);
}

void canvas_t::gradient_v(
	float x, float y, float w, float h, rgb_t top, rgb_t bottom, float a) {
	const float s = m->s;
	m->surf.gradient_v(x * s, y * s, w * s, h * s, top, bottom, a);
}

void canvas_t::disc(float cx, float cy, float r, rgb_t c, float a) {
	const float s = m->s;
	m->surf.disc(cx * s, cy * s, r * s, c, a);
}

void canvas_t::disc_gradient(
	float cx, float cy, float r, rgb_t top, rgb_t bottom, float a) {
	const float s = m->s;
	m->surf.disc_gradient(cx * s, cy * s, r * s, top, bottom, a);
}

void canvas_t::disc_soft(
	float cx, float cy, float r, float soft, rgb_t c, float a) {
	const float s = m->s;
	m->surf.disc_soft(cx * s, cy * s, r * s, soft * s, c, a);
}

void canvas_t::ring(
	float cx, float cy, float r, float thick, rgb_t c, float a) {
	const float s = m->s;
	m->surf.ring(cx * s, cy * s, r * s, thick * s, c, a);
}

void canvas_t::arc(float cx, float cy, float r, float thick, float a0, float a1,
	rgb_t c, float a) {
	const float s = m->s;
	m->surf.arc(cx * s, cy * s, r * s, thick * s, a0, a1, c, a);
}

void canvas_t::line(
	float x0, float y0, float x1, float y1, float thick, rgb_t c, float a) {
	const float s = m->s;
	m->surf.line(x0 * s, y0 * s, x1 * s, y1 * s, thick * s, c, a);
}

void canvas_t::polyline(const float* xy, int n, float thick, rgb_t c, float a) {
	if (n < 1) return;
	std::vector<float> p(static_cast<std::size_t>(n) * 2);
	for (std::size_t i = 0; i < p.size(); ++i)
		p[i] = xy[i] * m->s;
	m->surf.polyline(p.data(), n, thick * m->s, c, a);
}

void canvas_t::polygon(const float* xy, int n, rgb_t c, float a) {
	if (n < 3) return;
	std::vector<float> p(static_cast<std::size_t>(n) * 2);
	for (std::size_t i = 0; i < p.size(); ++i)
		p[i] = xy[i] * m->s;
	m->surf.polygon(p.data(), n, c, a);
}

void canvas_t::noise(float x, float y, float w, float h, rgb_t c, float amount,
	std::uint32_t seed) {
	const float s = m->s;
	m->surf.noise(x * s, y * s, w * s, h * s, c, amount, seed, m->scale);
}

void canvas_t::weave(
	float x, float y, float w, float h, float pitch, rgb_t c, float a) {
	const float s = m->s;
	m->surf.weave(x * s, y * s, w * s, h * s, pitch * s, c, a);
}

void canvas_t::text(float x, float y, const char* str, font_t font, float size,
	rgb_t c, align_t align, float tracking, float a) {
	const float s = m->s;
	m->surf.text(
		x * s, y * s, str, font, size * s, c, c, align, tracking * s, a);
}

void canvas_t::text_gradient(float x, float y, const char* str, font_t font,
	float size, rgb_t top, rgb_t bottom, align_t align, float tracking,
	float a) {
	const float s = m->s;
	m->surf.text(
		x * s, y * s, str, font, size * s, top, bottom, align, tracking * s, a);
}

float canvas_t::text_width(
	const char* str, font_t font, float size, float tracking) const {
	const float s = m->s;
	return detail::surface_t::text_width(str, font, size * s, tracking * s) / s;
}

void canvas_t::text_glow(float x, float y, const char* str, font_t font,
	float size, rgb_t c, float radius, float strength, align_t align,
	float tracking) {
	const float s = m->s;
	m->surf.text_glow(x * s, y * s, str, font, size * s, c, radius * s,
		strength, align, tracking * s);
}

void canvas_t::clip(float x, float y, float w, float h) {
	const float s = m->s;
	m->surf.set_clip(static_cast<int>(std::floor(x * s)),
		static_cast<int>(std::floor(y * s)),
		static_cast<int>(std::ceil((x + w) * s)),
		static_cast<int>(std::ceil((y + h) * s)));
}

void canvas_t::clip_reset() { m->surf.reset_clip(); }

} // namespace rvx::ui
