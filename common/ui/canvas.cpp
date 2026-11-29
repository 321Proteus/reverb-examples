/**
 * @file canvas.cpp
 * @brief Software rasteriser behind canvas_t (see canvas.h for the pixel
 * format).
 */
#include "canvas.h"

#include "font.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace rvx::ui::detail {

namespace {

float clamp01(float v) { return v < 0.f ? 0.f : (v > 1.f ? 1.f : v); }

/**
 * @brief Rasterises a shape over the float bounding box.
 * @param cov  coverage function (px, py) -> 0..1 evaluated at pixel centres
 * @param col  colour function (px, py) -> 0xRRGGBB
 */
template <class Cov, class Col>
void raster(canvas_t& cv, float x0, float y0, float x1, float y1, float alpha,
	Cov cov, Col col) {
	const int ix0 = std::max(0, static_cast<int>(std::floor(x0)));
	const int iy0 = std::max(0, static_cast<int>(std::floor(y0)));
	const int ix1 = std::min(cv.width(), static_cast<int>(std::ceil(x1)));
	const int iy1 = std::min(cv.height(), static_cast<int>(std::ceil(y1)));
	for (int y = iy0; y < iy1; ++y) {
		for (int x = ix0; x < ix1; ++x) {
			const float px = static_cast<float>(x) + 0.5f;
			const float py = static_cast<float>(y) + 0.5f;
			const float c = cov(px, py);
			if (c > 0.f) cv.blend(x, y, col(px, py), c * alpha);
		}
	}
}

/** Coverage from a signed distance in pixels (negative inside). */
float sd_cov(float sd) { return clamp01(0.5f - sd); }

struct flat_t {
	rgb_t c;
	rgb_t operator()(float, float) const { return c; }
};

} // namespace

rgb_t mix_rgb(rgb_t a, rgb_t b, float t) {
	t = clamp01(t);
	rgb_t out = 0;
	for (int sh = 16; sh >= 0; sh -= 8) {
		const float ca = static_cast<float>((a >> sh) & 0xff);
		const float cb = static_cast<float>((b >> sh) & 0xff);
		out |= static_cast<rgb_t>(ca + (cb - ca) * t + 0.5f) << sh;
	}
	return out;
}

void canvas_t::resize(int w, int h) {
	w_ = w < 0 ? 0 : w;
	h_ = h < 0 ? 0 : h;
	px_.assign(static_cast<std::size_t>(w_) * static_cast<std::size_t>(h_),
		0xff000000u);
}

void canvas_t::blend(int x, int y, rgb_t c, float a) {
	if (x < 0 || y < 0 || x >= w_ || y >= h_ || a <= 0.f) return;
	std::uint32_t& d =
		px_[static_cast<std::size_t>(y) * static_cast<std::size_t>(w_) +
			static_cast<std::size_t>(x)];
	if (a >= 1.f) {
		d = 0xff000000u | c;
		return;
	}
	const int ia = static_cast<int>(a * 256.f + 0.5f);
	std::uint32_t out = 0xff000000u;
	for (int sh = 16; sh >= 0; sh -= 8) {
		const int dc = static_cast<int>((d >> sh) & 0xff);
		const int sc = static_cast<int>((c >> sh) & 0xff);
		out |= static_cast<std::uint32_t>(dc + (sc - dc) * ia / 256) << sh;
	}
	d = out;
}

void canvas_t::fill(rgb_t c) {
	std::fill(px_.begin(), px_.end(), 0xff000000u | c);
}

void canvas_t::rect(int x, int y, int w, int h, rgb_t c, float a) {
	for (int j = std::max(0, y); j < std::min(h_, y + h); ++j)
		for (int i = std::max(0, x); i < std::min(w_, x + w); ++i)
			blend(i, j, c, a);
}

void canvas_t::gradient_v(int x, int y, int w, int h, rgb_t top, rgb_t bottom) {
	for (int j = std::max(0, y); j < std::min(h_, y + h); ++j) {
		const rgb_t c = mix_rgb(top, bottom,
			(static_cast<float>(j - y) + 0.5f) / static_cast<float>(h));
		for (int i = std::max(0, x); i < std::min(w_, x + w); ++i)
			blend(i, j, c, 1.f);
	}
}

void canvas_t::disc(float cx, float cy, float r, rgb_t c, float a) {
	raster(
		*this, cx - r - 1, cy - r - 1, cx + r + 1, cy + r + 1, a,
		[&](float px, float py) {
			return sd_cov(std::hypot(px - cx, py - cy) - r);
		},
		flat_t{ c });
}

void canvas_t::disc_gradient(
	float cx, float cy, float r, rgb_t top, rgb_t bottom, float a) {
	raster(
		*this, cx - r - 1, cy - r - 1, cx + r + 1, cy + r + 1, a,
		[&](float px, float py) {
			return sd_cov(std::hypot(px - cx, py - cy) - r);
		},
		[&](float, float py) {
			return mix_rgb(top, bottom, (py - (cy - r)) / (2.f * r));
		});
}

void canvas_t::disc_soft(
	float cx, float cy, float r, float soft, rgb_t c, float a) {
	const float ext = r + soft + 1;
	raster(
		*this, cx - ext, cy - ext, cx + ext, cy + ext, a,
		[&](float px, float py) {
			const float t = clamp01(
				(std::hypot(px - cx, py - cy) - (r - soft)) / (2.f * soft));
			return 1.f - t * t * (3.f - 2.f * t);
		},
		flat_t{ c });
}

void canvas_t::ring(
	float cx, float cy, float r, float thick, rgb_t c, float a) {
	const float ext = r + thick * 0.5f + 1;
	raster(
		*this, cx - ext, cy - ext, cx + ext, cy + ext, a,
		[&](float px, float py) {
			return sd_cov(
				std::fabs(std::hypot(px - cx, py - cy) - r) - thick * 0.5f);
		},
		flat_t{ c });
}

void canvas_t::arc(float cx, float cy, float r, float thick, float a0, float a1,
	rgb_t c, float a) {
	const float mid = (a0 + a1) * 0.5f;
	const float half = std::max(0.f, (a1 - a0) * 0.5f);
	const float sn = std::sin(half), cs = std::cos(half);
	const float mc = std::cos(mid), ms = std::sin(mid);
	const float rb = thick * 0.5f;
	const float ext = r + rb + 1;
	raster(
		*this, cx - ext, cy - ext, cx + ext, cy + ext, a,
		[&](float px, float py) {
			const float dx = px - cx, dy = py - cy;
			// Frame where the arc's bisector points along +y.
			const float u = std::fabs(-dx * ms + dy * mc);
			const float v = dx * mc + dy * ms;
			float sd;
			if (cs * u > sn * v) sd = std::hypot(u - sn * r, v - cs * r) - rb;
			else
				sd = std::fabs(std::hypot(u, v) - r) - rb;
			return sd_cov(sd);
		},
		flat_t{ c });
}

void canvas_t::rrect(
	float x, float y, float w, float h, float radius, rgb_t c, float a) {
	const float hx = w * 0.5f, hy = h * 0.5f;
	const float cx = x + hx, cy = y + hy;
	const float rad = std::min(radius, std::min(hx, hy));
	raster(
		*this, x - 1, y - 1, x + w + 1, y + h + 1, a,
		[&](float px, float py) {
			const float qx = std::fabs(px - cx) - (hx - rad);
			const float qy = std::fabs(py - cy) - (hy - rad);
			const float sd = std::hypot(std::max(qx, 0.f), std::max(qy, 0.f)) +
							 std::min(std::max(qx, qy), 0.f) - rad;
			return sd_cov(sd);
		},
		flat_t{ c });
}

void canvas_t::line(
	float x0, float y0, float x1, float y1, float thick, rgb_t c, float a) {
	const float rb = thick * 0.5f + 1;
	const float dx = x1 - x0, dy = y1 - y0;
	const float len2 = dx * dx + dy * dy;
	raster(
		*this, std::min(x0, x1) - rb, std::min(y0, y1) - rb,
		std::max(x0, x1) + rb, std::max(y0, y1) + rb, a,
		[&](float px, float py) {
			float t =
				len2 > 0.f ? ((px - x0) * dx + (py - y0) * dy) / len2 : 0.f;
			t = clamp01(t);
			return sd_cov(
				std::hypot(px - x0 - dx * t, py - y0 - dy * t) - thick * 0.5f);
		},
		flat_t{ c });
}

int canvas_t::text_width(const char* s, int scale, int spacing) {
	const int n = static_cast<int>(std::strlen(s));
	if (n == 0) return 0;
	return n * ((glyph_w + 1) * scale + spacing) - scale - spacing;
}

int canvas_t::text_height(int scale) { return glyph_h * scale; }

void canvas_t::text(int x, int y, const char* s, int scale, int spacing,
	rgb_t top, rgb_t bottom, float a) {
	const int adv = (glyph_w + 1) * scale + spacing;
	const float hh = static_cast<float>(glyph_h * scale);
	for (int i = 0; s[i]; ++i) {
		const std::uint8_t* g = glyph_rows(s[i]);
		if (!g) continue;
		for (int row = 0; row < glyph_h; ++row) {
			for (int sub = 0; sub < scale; ++sub) {
				const int py = y + row * scale + sub;
				const rgb_t c = mix_rgb(top, bottom,
					(static_cast<float>(row * scale + sub) + 0.5f) / hh);
				for (int col = 0; col < glyph_w; ++col) {
					if (!(g[row] & (1 << (glyph_w - 1 - col)))) continue;
					const int px = x + i * adv + col * scale;
					for (int k = 0; k < scale; ++k)
						blend(px + k, py, c, a);
				}
			}
		}
	}
}

void canvas_t::text_glow(int x, int y, const char* s, int scale, int spacing,
	int radius, rgb_t c, float strength) {
	const int pad = radius * 2;
	const int mw = text_width(s, scale, spacing) + 2 * pad;
	const int mh = text_height(scale) + 2 * pad;
	if (mw <= 0 || radius < 1) return;
	std::vector<float> m(
		static_cast<std::size_t>(mw) * static_cast<std::size_t>(mh), 0.f),
		tmp(m.size());
	const int adv = (glyph_w + 1) * scale + spacing;
	auto at = [&](std::vector<float>& v, int i, int j) -> float& {
		return v[static_cast<std::size_t>(j) * static_cast<std::size_t>(mw) +
				 static_cast<std::size_t>(i)];
	};
	for (int i = 0; s[i]; ++i) {
		const std::uint8_t* g = glyph_rows(s[i]);
		if (!g) continue;
		for (int row = 0; row < glyph_h; ++row)
			for (int col = 0; col < glyph_w; ++col)
				if (g[row] & (1 << (glyph_w - 1 - col)))
					for (int sy = 0; sy < scale; ++sy)
						for (int sx = 0; sx < scale; ++sx)
							at(m, pad + i * adv + col * scale + sx,
								pad + row * scale + sy) = 1.f;
	}
	// Three box-blur passes approximate a gaussian.
	const float norm = 1.f / static_cast<float>(2 * (radius / 2 + 1) + 1);
	const int br = radius / 2 + 1;
	for (int pass = 0; pass < 3; ++pass) {
		for (int j = 0; j < mh; ++j)
			for (int i = 0; i < mw; ++i) {
				float sum = 0;
				for (int k = -br; k <= br; ++k)
					if (i + k >= 0 && i + k < mw) sum += at(m, i + k, j);
				at(tmp, i, j) = sum * norm;
			}
		for (int j = 0; j < mh; ++j)
			for (int i = 0; i < mw; ++i) {
				float sum = 0;
				for (int k = -br; k <= br; ++k)
					if (j + k >= 0 && j + k < mh) sum += at(tmp, i, j + k);
				at(m, i, j) = sum * norm;
			}
	}
	for (int j = 0; j < mh; ++j)
		for (int i = 0; i < mw; ++i)
			blend(x - pad + i, y - pad + j, c, clamp01(at(m, i, j) * strength));
}

} // namespace rvx::ui::detail
