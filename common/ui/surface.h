/**
 * @file surface.h
 * @brief Internal physical-pixel software rasteriser behind rvx::ui::canvas_t
 * (anti-aliased shapes, bitmap/stroked-font text, glow, textures).
 *
 * Pixel layout: one `std::uint32_t` per pixel, 0xAARRGGBB in native
 * (little-endian) order, i.e. the bytes in memory are B, G, R, A. Alpha is
 * always 0xFF and must be ignored by consumers. This is directly usable as a
 * CGImage (kCGBitmapByteOrder32Little | kCGImageAlphaNoneSkipFirst), a Win32
 * top-down BI_RGB 32 bpp DIB and an X11 24-bit TrueColor ZPixmap with
 * 0xff0000/0x00ff00/0x0000ff masks.
 *
 * All coordinates are in physical pixels; the public canvas applies its scale.
 * Float coordinates address pixel edges (pixel (0,0) covers [0,1) x [0,1)).
 * Shapes are rasterised from distance fields with ~1px anti-aliasing.
 */
#pragma once

#include "rvx/canvas.h"

#include <cstdint>
#include <vector>

namespace rvx::ui::detail {

/** Linear interpolation between two 0xRRGGBB colours. */
rgb_t mix_rgb(rgb_t a, rgb_t b, float t);

/** A w x h pixel buffer plus drawing primitives. */
class surface_t {
public:
	surface_t(int w, int h);

	int width() const { return w_; }
	int height() const { return h_; }
	std::uint32_t* data() { return px_.data(); }
	const std::uint32_t* data() const { return px_.data(); }

	/** Restricts drawing to [x0, x1) x [y0, y1) (clamped to the surface). */
	void set_clip(int x0, int y0, int x1, int y1);
	void reset_clip();

	/** Blends colour `c` over pixel (x, y) with opacity `a`; clipped. */
	void blend(int x, int y, rgb_t c, float a);

	void fill(rgb_t c);
	/** Axis-aligned rectangle with exact edge coverage. */
	void rect(float x, float y, float w, float h, rgb_t c, float a);
	void gradient_v(
		float x, float y, float w, float h, rgb_t top, rgb_t bottom, float a);
	void rrect(
		float x, float y, float w, float h, float radius, rgb_t c, float a);
	void rrect_outline(float x, float y, float w, float h, float radius,
		float thick, rgb_t c, float a);

	void disc(float cx, float cy, float r, rgb_t c, float a);
	void disc_gradient(
		float cx, float cy, float r, rgb_t top, rgb_t bottom, float a);
	void disc_soft(float cx, float cy, float r, float soft, rgb_t c, float a);
	void ring(float cx, float cy, float r, float thick, rgb_t c, float a);
	void arc(float cx, float cy, float r, float thick, float a0, float a1,
		rgb_t c, float a);
	void line(
		float x0, float y0, float x1, float y1, float thick, rgb_t c, float a);
	void polyline(const float* xy, int n, float thick, rgb_t c, float a);
	void polygon(const float* xy, int n, rgb_t c, float a);

	/** Speckle in cells of `grain` x `grain` pixels. */
	void noise(float x, float y, float w, float h, rgb_t c, float amount,
		std::uint32_t seed, int grain);
	void weave(
		float x, float y, float w, float h, float pitch, rgb_t c, float a);

	/** Width in pixels of `s`. */
	static float text_width(
		const char* s, font_t font, float size, float tracking);
	/** Text with its ink top at y; colour fades from `top` to `bottom`. */
	void text(float x, float y, const char* s, font_t font, float size,
		rgb_t top, rgb_t bottom, align_t align, float tracking, float a);
	void text_glow(float x, float y, const char* s, font_t font, float size,
		rgb_t c, float radius, float strength, align_t align, float tracking);

private:
	int w_ = 0, h_ = 0;
	int cx0_ = 0, cy0_ = 0, cx1_ = 0, cy1_ = 0;
	std::vector<std::uint32_t> px_;

	template <class Cov, class Col>
	void raster(
		float x0, float y0, float x1, float y1, float alpha, Cov cov, Col col);
};

} // namespace rvx::ui::detail
