/**
 * @file surface.cpp
 * @brief Software rasteriser behind canvas_t (see surface.h for the pixel
 * format).
 */
#include "surface.h"

#include "font.h"
#include "font_line.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace rvx::ui::detail {

namespace {

float clamp01(float v) { return v < 0.f ? 0.f : (v > 1.f ? 1.f : v); }

/** Coverage from a signed distance in pixels (negative inside). */
float sd_cov(float sd) { return clamp01(0.5f - sd); }

struct flat_t {
	rgb_t c;
	rgb_t operator()(float, float) const { return c; }
};

/** Distance from (px, py) to the segment (x0, y0)-(x1, y1). */
float seg_dist(
	float px, float py, float x0, float y0, float x1, float y1, float len2) {
	const float dx = x1 - x0, dy = y1 - y0;
	float t = len2 > 0.f ? ((px - x0) * dx + (py - y0) * dy) / len2 : 0.f;
	t = clamp01(t);
	return std::hypot(px - x0 - dx * t, py - y0 - dy * t);
}

/** A coverage buffer (physical pixels) for text, blurred for glows. */
struct mask_t {
	int x = 0, y = 0, w = 0, h = 0;
	std::vector<float> a;
	mask_t(int x_, int y_, int w_, int h_)
		: x(x_), y(y_), w(std::max(0, w_)), h(std::max(0, h_)),
		  a(static_cast<std::size_t>(w) * static_cast<std::size_t>(h), 0.f) {}
	float& at(int i, int j) {
		return a[static_cast<std::size_t>(j) * static_cast<std::size_t>(w) +
				 static_cast<std::size_t>(i)];
	}
};

/** Max-combines the round-capped stroke through `pts` into the mask. */
void stroke_mask(mask_t& m, const std::vector<float>& pts, float thick) {
	const float rb = thick * 0.5f;
	const std::size_t n = pts.size() / 2;
	for (std::size_t k = 0; k < std::max<std::size_t>(n, 2) - 1; ++k) {
		const float x0 = pts[2 * k], y0 = pts[2 * k + 1];
		const std::size_t k1 = std::min(k + 1, n - 1);
		const float x1 = pts[2 * k1], y1 = pts[2 * k1 + 1];
		const float len2 = (x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0);
		const int i0 = std::max(
			0, static_cast<int>(std::floor(std::min(x0, x1) - rb - 1)) - m.x);
		const int i1 = std::min(
			m.w, static_cast<int>(std::ceil(std::max(x0, x1) + rb + 1)) - m.x);
		const int j0 = std::max(
			0, static_cast<int>(std::floor(std::min(y0, y1) - rb - 1)) - m.y);
		const int j1 = std::min(
			m.h, static_cast<int>(std::ceil(std::max(y0, y1) + rb + 1)) - m.y);
		for (int j = j0; j < j1; ++j)
			for (int i = i0; i < i1; ++i) {
				const float px = static_cast<float>(m.x + i) + 0.5f;
				const float py = static_cast<float>(m.y + j) + 0.5f;
				const float c =
					sd_cov(seg_dist(px, py, x0, y0, x1, y1, len2) - rb);
				float& d = m.at(i, j);
				if (c > d) d = c;
			}
	}
}

/** Stroke thickness (pixels) of the line font at cap height `size`. */
float line_thick(float size) { return size * 0.1f + 0.4f; }

/** Geometry of a laid out string, all in pixels. */
struct text_geom_t {
	float width;
	float height; ///< ink height of a capital (`size`, or whole font pixels)
	int px;		  ///< pixel font: pixels per font pixel
	int track;	  ///< pixel font: integer tracking
	float unit;	  ///< line font: pixels per grid unit
	float thick;  ///< line font: stroke thickness
	float track_f;
};

text_geom_t geometry(const char* s, font_t font, float size, float tracking) {
	text_geom_t g{};
	const int n = static_cast<int>(std::strlen(s));
	if (font == font_t::pixel) {
		g.px = std::max(1, static_cast<int>(std::lround(size / glyph_h)));
		g.track = static_cast<int>(std::lround(tracking));
		g.height = static_cast<float>(glyph_h * g.px);
		g.width = n ? static_cast<float>(
						  n * ((glyph_w + 1) * g.px + g.track) - g.px - g.track)
					: 0.f;
	} else {
		g.thick = line_thick(size);
		g.unit = std::max(0.1f, (size - g.thick) / line_cap);
		g.track_f = tracking;
		g.height = size;
		float pen = 0.f;
		for (int i = 0; i < n; ++i)
			pen += (line_glyph(static_cast<unsigned char>(s[i])).w + line_gap) *
					   g.unit +
				   tracking;
		g.width = n ? pen - line_gap * g.unit - tracking + g.thick : 0.f;
	}
	return g;
}

/**
 * Builds the coverage mask of `s` with its ink box's top-left at (x, y),
 * padded by `pad` pixels on every side.
 */
mask_t text_mask(const char* s, font_t font, const text_geom_t& g, float x,
	float y, int pad) {
	const int n = static_cast<int>(std::strlen(s));
	const int x0 = static_cast<int>(std::floor(x));
	const int y0 = static_cast<int>(std::floor(y));
	const float extra = font == font_t::line ? g.height * 0.36f : 0.f;
	mask_t m(x0 - pad, y0 - pad,
		static_cast<int>(std::ceil(g.width)) + 2 * pad + 2,
		static_cast<int>(std::ceil(g.height + extra)) + 2 * pad + 2);
	if (font == font_t::pixel) {
		const int adv = (glyph_w + 1) * g.px + g.track;
		for (int i = 0; i < n; ++i) {
			const std::uint8_t* gl = glyph_rows(s[i]);
			if (!gl) continue;
			for (int row = 0; row < glyph_h; ++row)
				for (int col = 0; col < glyph_w; ++col) {
					if (!(gl[row] & (1 << (glyph_w - 1 - col)))) continue;
					for (int sy = 0; sy < g.px; ++sy)
						for (int sx = 0; sx < g.px; ++sx) {
							const int ii = pad + i * adv + col * g.px + sx;
							const int jj = pad + row * g.px + sy;
							if (ii < m.w && jj < m.h) m.at(ii, jj) = 1.f;
						}
				}
		}
		return m;
	}
	float pen = x;
	const float oy = y + g.thick * 0.5f;
	for (int i = 0; i < n; ++i) {
		const line_glyph_t& gl = line_glyph(static_cast<unsigned char>(s[i]));
		const float ox = pen + g.thick * 0.5f;
		for (const auto& st : gl.strokes) {
			std::vector<float> pts;
			pts.reserve(st.size() * 2);
			for (const line_pt_t& p : st) {
				pts.push_back(ox + p.x * g.unit);
				pts.push_back(oy + p.y * g.unit);
			}
			stroke_mask(m, pts, g.thick);
		}
		pen += (gl.w + line_gap) * g.unit + g.track_f;
	}
	return m;
}

/** Approximate gaussian blur: three box passes. */
void blur(mask_t& m, int radius) {
	const int br = radius / 2 + 1;
	const float norm = 1.f / static_cast<float>(2 * br + 1);
	std::vector<float> tmp(m.a.size());
	auto at = [&](std::vector<float>& v, int i, int j) -> float& {
		return v[static_cast<std::size_t>(j) * static_cast<std::size_t>(m.w) +
				 static_cast<std::size_t>(i)];
	};
	for (int pass = 0; pass < 3; ++pass) {
		for (int j = 0; j < m.h; ++j)
			for (int i = 0; i < m.w; ++i) {
				float sum = 0;
				for (int k = std::max(0, i - br);
					k <= std::min(m.w - 1, i + br); ++k)
					sum += m.at(k, j);
				at(tmp, i, j) = sum * norm;
			}
		for (int j = 0; j < m.h; ++j)
			for (int i = 0; i < m.w; ++i) {
				float sum = 0;
				for (int k = std::max(0, j - br);
					k <= std::min(m.h - 1, j + br); ++k)
					sum += at(tmp, i, k);
				m.at(i, j) = sum * norm;
			}
	}
}

float aligned_left(float x, float width, align_t al) {
	return al == align_t::center ? x - width * 0.5f
								 : (al == align_t::right ? x - width : x);
}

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

surface_t::surface_t(int w, int h)
	: w_(std::max(0, w)), h_(std::max(0, h)), cx1_(w_), cy1_(h_),
	  px_(static_cast<std::size_t>(w_) * static_cast<std::size_t>(h_),
		  0xff000000u) {}

void surface_t::set_clip(int x0, int y0, int x1, int y1) {
	cx0_ = std::max(0, x0);
	cy0_ = std::max(0, y0);
	cx1_ = std::max(cx0_, std::min(w_, x1));
	cy1_ = std::max(cy0_, std::min(h_, y1));
}

void surface_t::reset_clip() {
	cx0_ = cy0_ = 0;
	cx1_ = w_;
	cy1_ = h_;
}

void surface_t::blend(int x, int y, rgb_t c, float a) {
	if (x < cx0_ || y < cy0_ || x >= cx1_ || y >= cy1_ || a <= 0.f) return;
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
		const int diff = (sc - dc) * ia;
		out |= static_cast<std::uint32_t>(
				   dc + (diff + (diff >= 0 ? 128 : -128)) / 256)
			   << sh;
	}
	d = out;
}

template <class Cov, class Col>
void surface_t::raster(
	float x0, float y0, float x1, float y1, float alpha, Cov cov, Col col) {
	const int ix0 = std::max(cx0_, static_cast<int>(std::floor(x0)));
	const int iy0 = std::max(cy0_, static_cast<int>(std::floor(y0)));
	const int ix1 = std::min(cx1_, static_cast<int>(std::ceil(x1)));
	const int iy1 = std::min(cy1_, static_cast<int>(std::ceil(y1)));
	for (int y = iy0; y < iy1; ++y) {
		for (int x = ix0; x < ix1; ++x) {
			const float px = static_cast<float>(x) + 0.5f;
			const float py = static_cast<float>(y) + 0.5f;
			const float c = cov(px, py);
			if (c > 0.f) blend(x, y, col(px, py), c * alpha);
		}
	}
}

void surface_t::fill(rgb_t c) {
	std::fill(px_.begin(), px_.end(), 0xff000000u | c);
}

void surface_t::rect(float x, float y, float w, float h, rgb_t c, float a) {
	gradient_v(x, y, w, h, c, c, a);
}

void surface_t::gradient_v(
	float x, float y, float w, float h, rgb_t top, rgb_t bottom, float a) {
	if (w <= 0.f || h <= 0.f) return;
	const float x1 = x + w, y1 = y + h;
	const int ix0 = std::max(cx0_, static_cast<int>(std::floor(x)));
	const int iy0 = std::max(cy0_, static_cast<int>(std::floor(y)));
	const int ix1 = std::min(cx1_, static_cast<int>(std::ceil(x1)));
	const int iy1 = std::min(cy1_, static_cast<int>(std::ceil(y1)));
	for (int j = iy0; j < iy1; ++j) {
		const float fy = clamp01(std::min(static_cast<float>(j + 1), y1) -
								 std::max(static_cast<float>(j), y));
		const rgb_t c =
			top == bottom
				? top
				: mix_rgb(top, bottom, (static_cast<float>(j) + 0.5f - y) / h);
		for (int i = ix0; i < ix1; ++i) {
			const float fx = clamp01(std::min(static_cast<float>(i + 1), x1) -
									 std::max(static_cast<float>(i), x));
			blend(i, j, c, a * fx * fy);
		}
	}
}

void surface_t::disc(float cx, float cy, float r, rgb_t c, float a) {
	raster(
		cx - r - 1, cy - r - 1, cx + r + 1, cy + r + 1, a,
		[&](float px, float py) {
			return sd_cov(std::hypot(px - cx, py - cy) - r);
		},
		flat_t{ c });
}

void surface_t::disc_gradient(
	float cx, float cy, float r, rgb_t top, rgb_t bottom, float a) {
	raster(
		cx - r - 1, cy - r - 1, cx + r + 1, cy + r + 1, a,
		[&](float px, float py) {
			return sd_cov(std::hypot(px - cx, py - cy) - r);
		},
		[&](float, float py) {
			return mix_rgb(top, bottom, (py - (cy - r)) / (2.f * r));
		});
}

void surface_t::disc_soft(
	float cx, float cy, float r, float soft, rgb_t c, float a) {
	const float ext = r + soft + 1;
	const float s2 = std::max(soft, 0.001f);
	raster(
		cx - ext, cy - ext, cx + ext, cy + ext, a,
		[&](float px, float py) {
			const float t =
				clamp01((std::hypot(px - cx, py - cy) - (r - s2)) / (2.f * s2));
			return 1.f - t * t * (3.f - 2.f * t);
		},
		flat_t{ c });
}

void surface_t::ring(
	float cx, float cy, float r, float thick, rgb_t c, float a) {
	const float ext = r + thick * 0.5f + 1;
	raster(
		cx - ext, cy - ext, cx + ext, cy + ext, a,
		[&](float px, float py) {
			return sd_cov(
				std::fabs(std::hypot(px - cx, py - cy) - r) - thick * 0.5f);
		},
		flat_t{ c });
}

void surface_t::arc(float cx, float cy, float r, float thick, float a0,
	float a1, rgb_t c, float a) {
	const float mid = (a0 + a1) * 0.5f;
	const float half = std::max(0.f, (a1 - a0) * 0.5f);
	const float sn = std::sin(half), cs = std::cos(half);
	const float mc = std::cos(mid), ms = std::sin(mid);
	const float rb = thick * 0.5f;
	const float ext = r + rb + 1;
	raster(
		cx - ext, cy - ext, cx + ext, cy + ext, a,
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

namespace {
/** Signed distance to a rounded box centred (cx, cy) with half sizes. */
float rbox_sd(
	float px, float py, float cx, float cy, float hx, float hy, float rad) {
	const float qx = std::fabs(px - cx) - (hx - rad);
	const float qy = std::fabs(py - cy) - (hy - rad);
	return std::hypot(std::max(qx, 0.f), std::max(qy, 0.f)) +
		   std::min(std::max(qx, qy), 0.f) - rad;
}
} // namespace

void surface_t::rrect(
	float x, float y, float w, float h, float radius, rgb_t c, float a) {
	const float hx = w * 0.5f, hy = h * 0.5f;
	const float rad = std::max(0.f, std::min(radius, std::min(hx, hy)));
	raster(
		x - 1, y - 1, x + w + 1, y + h + 1, a,
		[&](float px, float py) {
			return sd_cov(rbox_sd(px, py, x + hx, y + hy, hx, hy, rad));
		},
		flat_t{ c });
}

void surface_t::rrect_outline(float x, float y, float w, float h, float radius,
	float thick, rgb_t c, float a) {
	const float hx = w * 0.5f, hy = h * 0.5f;
	const float rad = std::max(0.f, std::min(radius, std::min(hx, hy)));
	raster(
		x - 1, y - 1, x + w + 1, y + h + 1, a,
		[&](float px, float py) {
			const float sd = rbox_sd(px, py, x + hx, y + hy, hx, hy, rad);
			return sd_cov(std::max(sd, -thick - sd));
		},
		flat_t{ c });
}

void surface_t::line(
	float x0, float y0, float x1, float y1, float thick, rgb_t c, float a) {
	const float rb = thick * 0.5f + 1;
	const float len2 = (x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0);
	raster(
		std::min(x0, x1) - rb, std::min(y0, y1) - rb, std::max(x0, x1) + rb,
		std::max(y0, y1) + rb, a,
		[&](float px, float py) {
			return sd_cov(
				seg_dist(px, py, x0, y0, x1, y1, len2) - thick * 0.5f);
		},
		flat_t{ c });
}

void surface_t::polyline(
	const float* xy, int n, float thick, rgb_t c, float a) {
	if (n < 1) return;
	if (n == 1) {
		line(xy[0], xy[1], xy[0], xy[1], thick, c, a);
		return;
	}
	float bx0 = xy[0], by0 = xy[1], bx1 = xy[0], by1 = xy[1];
	for (int i = 1; i < n; ++i) {
		bx0 = std::min(bx0, xy[2 * i]);
		bx1 = std::max(bx1, xy[2 * i]);
		by0 = std::min(by0, xy[2 * i + 1]);
		by1 = std::max(by1, xy[2 * i + 1]);
	}
	const float rb = thick * 0.5f + 1;
	raster(
		bx0 - rb, by0 - rb, bx1 + rb, by1 + rb, a,
		[&](float px, float py) {
			float d = 1e9f;
			for (int i = 0; i + 1 < n; ++i) {
				const float x0 = xy[2 * i], y0 = xy[2 * i + 1];
				const float x1 = xy[2 * i + 2], y1 = xy[2 * i + 3];
				d = std::min(
					d, seg_dist(px, py, x0, y0, x1, y1,
						   (x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0)));
			}
			return sd_cov(d - thick * 0.5f);
		},
		flat_t{ c });
}

void surface_t::polygon(const float* xy, int n, rgb_t c, float a) {
	if (n < 3) return;
	float area = 0, bx0 = xy[0], by0 = xy[1], bx1 = xy[0], by1 = xy[1];
	for (int i = 0; i < n; ++i) {
		const int j = (i + 1) % n;
		area += xy[2 * i] * xy[2 * j + 1] - xy[2 * j] * xy[2 * i + 1];
		bx0 = std::min(bx0, xy[2 * i]);
		bx1 = std::max(bx1, xy[2 * i]);
		by0 = std::min(by0, xy[2 * i + 1]);
		by1 = std::max(by1, xy[2 * i + 1]);
	}
	const float sgn = area >= 0.f ? 1.f : -1.f;
	raster(
		bx0 - 1, by0 - 1, bx1 + 1, by1 + 1, a,
		[&](float px, float py) {
			float sd = -1e9f;
			for (int i = 0; i < n; ++i) {
				const int j = (i + 1) % n;
				const float ex = xy[2 * j] - xy[2 * i];
				const float ey = xy[2 * j + 1] - xy[2 * i + 1];
				const float len = std::hypot(ex, ey);
				if (len <= 0.f) continue;
				// outward normal for a y-down, positive-area polygon: (ey, -ex)
				const float d =
					sgn * ((px - xy[2 * i]) * ey - (py - xy[2 * i + 1]) * ex) /
					len;
				sd = std::max(sd, d);
			}
			return sd_cov(sd);
		},
		flat_t{ c });
}

void surface_t::noise(float x, float y, float w, float h, rgb_t c, float amount,
	std::uint32_t seed, int grain) {
	const int g = std::max(1, grain);
	const int ix0 = std::max(cx0_, static_cast<int>(std::floor(x)));
	const int iy0 = std::max(cy0_, static_cast<int>(std::floor(y)));
	const int ix1 = std::min(cx1_, static_cast<int>(std::ceil(x + w)));
	const int iy1 = std::min(cy1_, static_cast<int>(std::ceil(y + h)));
	for (int j = iy0; j < iy1; ++j)
		for (int i = ix0; i < ix1; ++i) {
			std::uint32_t k = static_cast<std::uint32_t>(i / g) * 374761393u +
							  static_cast<std::uint32_t>(j / g) * 668265263u +
							  seed * 2246822519u;
			k = (k ^ (k >> 13)) * 1274126177u;
			k ^= k >> 16;
			blend(i, j, c, amount * static_cast<float>(k & 0xffff) / 65535.f);
		}
}

void surface_t::weave(
	float x, float y, float w, float h, float pitch, rgb_t c, float a) {
	if (pitch < 1.f) return;
	const int ix0 = std::max(cx0_, static_cast<int>(std::floor(x)));
	const int iy0 = std::max(cy0_, static_cast<int>(std::floor(y)));
	const int ix1 = std::min(cx1_, static_cast<int>(std::ceil(x + w)));
	const int iy1 = std::min(cy1_, static_cast<int>(std::ceil(y + h)));
	const float half = std::max(0.5f, pitch * 0.2f);
	for (int j = iy0; j < iy1; ++j)
		for (int i = ix0; i < ix1; ++i) {
			const float u = (static_cast<float>(i) + 0.5f - x) / pitch;
			const float v = (static_cast<float>(j) + 0.5f - y) / pitch;
			const float fu = u - std::floor(u), fv = v - std::floor(v);
			const float du = std::fabs(fu - 0.5f) * pitch;
			const float dv = std::fabs(fv - 0.5f) * pitch;
			const float cu = clamp01(0.5f + half - du);
			const float cv = clamp01(0.5f + half - dv);
			// Over/under: threads alternate which direction is on top.
			const bool odd = (static_cast<int>(std::floor(u)) +
								 static_cast<int>(std::floor(v))) &
							 1;
			const float cov =
				odd ? std::max(cu, cv * 0.7f) : std::max(cu * 0.7f, cv);
			blend(i, j, c, a * cov);
		}
}

float surface_t::text_width(
	const char* s, font_t font, float size, float tracking) {
	return geometry(s, font, size, tracking).width;
}

void surface_t::text(float x, float y, const char* s, font_t font, float size,
	rgb_t top, rgb_t bottom, align_t align, float tracking, float a) {
	const text_geom_t g = geometry(s, font, size, tracking);
	if (g.width <= 0.f) return;
	float xl = aligned_left(x, g.width, align);
	float yt = y;
	if (font == font_t::pixel) {
		xl = std::floor(xl + 0.5f);
		yt = std::floor(yt + 0.5f);
	}
	mask_t m = text_mask(s, font, g, xl, yt, 0);
	for (int j = 0; j < m.h; ++j) {
		const rgb_t col =
			top == bottom
				? top
				: mix_rgb(top, bottom,
					  (static_cast<float>(m.y + j) + 0.5f - yt) / g.height);
		for (int i = 0; i < m.w; ++i) {
			const float cov = m.at(i, j);
			if (cov > 0.f) blend(m.x + i, m.y + j, col, cov * a);
		}
	}
}

void surface_t::text_glow(float x, float y, const char* s, font_t font,
	float size, rgb_t c, float radius, float strength, align_t align,
	float tracking) {
	const int rad = static_cast<int>(std::lround(radius));
	const text_geom_t g = geometry(s, font, size, tracking);
	if (g.width <= 0.f || rad < 1) return;
	float xl = aligned_left(x, g.width, align);
	float yt = y;
	if (font == font_t::pixel) {
		xl = std::floor(xl + 0.5f);
		yt = std::floor(yt + 0.5f);
	}
	mask_t m = text_mask(s, font, g, xl, yt, rad * 2);
	blur(m, rad);
	for (int j = 0; j < m.h; ++j)
		for (int i = 0; i < m.w; ++i)
			blend(m.x + i, m.y + j, c, clamp01(m.at(i, j) * strength));
}

} // namespace rvx::ui::detail
