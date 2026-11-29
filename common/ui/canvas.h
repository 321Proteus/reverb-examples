/**
 * @file canvas.h
 * @brief Tiny software renderer: anti-aliased shapes and bitmap-font text
 * drawn into a 32-bit pixel buffer.
 *
 * Pixel layout: one `std::uint32_t` per pixel, 0xAARRGGBB in native
 * (little-endian) order, i.e. the bytes in memory are B, G, R, A. Alpha is
 * always 0xFF and must be ignored by consumers. This is directly usable as a
 * CGImage (kCGBitmapByteOrder32Little | kCGImageAlphaNoneSkipFirst), a Win32
 * top-down BI_RGB 32 bpp DIB and an X11 24-bit TrueColor ZPixmap with
 * 0xff0000/0x00ff00/0x0000ff masks.
 *
 * All coordinates are in physical pixels; the caller applies its scale
 * factor. Float coordinates address pixel edges (pixel (0,0) covers
 * [0,1) x [0,1)). Shapes are rasterised from distance fields with ~1px
 * anti-aliasing.
 */
#pragma once

#include "rvx/ui.h"

#include <cstdint>
#include <vector>

namespace rvx::ui::detail {

/** Linear interpolation between two 0xRRGGBB colours. */
rgb_t mix_rgb(rgb_t a, rgb_t b, float t);

/** A w x h pixel buffer plus drawing primitives. */
class canvas_t {
public:
	canvas_t() = default;
	canvas_t(int w, int h) { resize(w, h); }

	/** Reallocates (contents become black). */
	void resize(int w, int h);
	int width() const { return w_; }
	int height() const { return h_; }
	std::uint32_t* data() { return px_.data(); }
	const std::uint32_t* data() const { return px_.data(); }

	/** Blends colour `c` over pixel (x, y) with opacity `a` (0..1); clipped. */
	void blend(int x, int y, rgb_t c, float a);

	void fill(rgb_t c);
	/** Axis-aligned integer rectangle. */
	void rect(int x, int y, int w, int h, rgb_t c, float a = 1.f);
	/** Vertical gradient over the integer rectangle (opaque). */
	void gradient_v(int x, int y, int w, int h, rgb_t top, rgb_t bottom);

	/** Filled circle. */
	void disc(float cx, float cy, float r, rgb_t c, float a = 1.f);
	/** Filled circle shaded with a vertical gradient. */
	void disc_gradient(
		float cx, float cy, float r, rgb_t top, rgb_t bottom, float a = 1.f);
	/** Circle whose edge fades out over [r - soft, r + soft]; for shadows. */
	void disc_soft(
		float cx, float cy, float r, float soft, rgb_t c, float a = 1.f);
	/** Ring whose centre line has radius r. */
	void ring(float cx, float cy, float r, float thick, rgb_t c, float a = 1.f);
	/**
	 * Arc with round caps. Angles in radians, 0 = east, increasing clockwise
	 * on screen (y down); a1 >= a0, sweep at most 2*pi.
	 */
	void arc(float cx, float cy, float r, float thick, float a0, float a1,
		rgb_t c, float a = 1.f);
	/** Rounded rectangle. */
	void rrect(float x, float y, float w, float h, float radius, rgb_t c,
		float a = 1.f);
	/** Line segment with round caps. */
	void line(float x0, float y0, float x1, float y1, float thick, rgb_t c,
		float a = 1.f);

	/** Width in pixels of `s` rendered with text(). */
	static int text_width(const char* s, int scale, int spacing);
	/** Height in pixels of a line of text. */
	static int text_height(int scale);
	/**
	 * Bitmap-font text with its top-left at (x, y). `scale` is the integer
	 * size of one font pixel, `spacing` extra pixels between glyphs. The
	 * colour fades from `top` to `bottom` over the text height.
	 */
	void text(int x, int y, const char* s, int scale, int spacing, rgb_t top,
		rgb_t bottom, float a = 1.f);
	/** Soft glow behind text of the same geometry (blur radius in pixels). */
	void text_glow(int x, int y, const char* s, int scale, int spacing,
		int radius, rgb_t c, float strength);

private:
	int w_ = 0, h_ = 0;
	std::vector<std::uint32_t> px_;
};

} // namespace rvx::ui::detail
