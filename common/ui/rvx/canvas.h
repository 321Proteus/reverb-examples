/**
 * @file canvas.h
 * @brief The drawing surface skins paint on: anti-aliased shapes and two
 * typefaces, in logical coordinates (the canvas applies the render scale).
 *
 * Coordinates are floats in logical pixels, origin top-left, y down. Angles
 * are radians, 0 = east, increasing clockwise on screen. Every primitive takes
 * an opacity `a` (0..1) and blends over what is already there.
 */
#pragma once

#include "rvx/ui.h"

#include <cstdint>
#include <memory>

namespace rvx::ui {

/** Linear interpolation between two colours. */
rgb_t mix(rgb_t a, rgb_t b, float t);

enum class font_t {
	pixel, ///< 5x7 bitmap font, scaled by whole font pixels: crisp, retro
	line,  ///< stroked vector font (round caps), any size: clean, engraved
};

enum class align_t { left, center, right };

class canvas_t {
public:
	/** A canvas of w x h logical pixels rendered at `scale` (1 or 2). */
	canvas_t(int w, int h, int scale);
	~canvas_t();
	canvas_t(const canvas_t&) = delete;
	canvas_t& operator=(const canvas_t&) = delete;

	int width() const;	///< logical
	int height() const; ///< logical
	int scale() const;

	/** Physical pixels, 0xAARRGGBB native-endian (bytes B, G, R, A). */
	const std::uint32_t* pixels() const;
	std::uint32_t* pixels();

	void fill(rgb_t c);
	void rect(float x, float y, float w, float h, rgb_t c, float a = 1.f);
	void rrect(float x, float y, float w, float h, float radius, rgb_t c,
		float a = 1.f);
	/** Outline drawn inside the rectangle's bounds. */
	void rrect_outline(float x, float y, float w, float h, float radius,
		float thick, rgb_t c, float a = 1.f);
	/** Vertical gradient (use sparingly). */
	void gradient_v(float x, float y, float w, float h, rgb_t top, rgb_t bottom,
		float a = 1.f);

	void disc(float cx, float cy, float r, rgb_t c, float a = 1.f);
	/** Disc whose edge fades over [r - soft, r + soft]: shadows, lamps. */
	void disc_soft(
		float cx, float cy, float r, float soft, rgb_t c, float a = 1.f);
	/** Disc shaded with a vertical gradient from `top` to `bottom`. */
	void disc_gradient(
		float cx, float cy, float r, rgb_t top, rgb_t bottom, float a = 1.f);
	/** Ring whose centre line has radius r. */
	void ring(float cx, float cy, float r, float thick, rgb_t c, float a = 1.f);
	/** Arc with round caps from a0 to a1 (a1 >= a0). */
	void arc(float cx, float cy, float r, float thick, float a0, float a1,
		rgb_t c, float a = 1.f);
	/** Line with round caps. */
	void line(float x0, float y0, float x1, float y1, float thick, rgb_t c,
		float a = 1.f);
	/** Connected line through n points (xy = x0, y0, x1, y1, ...). */
	void polyline(const float* xy, int n, float thick, rgb_t c, float a = 1.f);
	/** Filled convex polygon of n points. */
	void polygon(const float* xy, int n, rgb_t c, float a = 1.f);

	/** Deterministic speckle texture (tolex, paper, hammered paint). */
	void noise(float x, float y, float w, float h, rgb_t c, float amount,
		std::uint32_t seed = 1);
	/** Crossed fine lines (grille cloth, mesh); `pitch` between threads. */
	void weave(float x, float y, float w, float h, float pitch, rgb_t c,
		float a = 1.f);

	/**
	 * Text with its top at y, aligned on x. `size` is the cap height in
	 * logical pixels (pixel font: rounded to whole font pixels). `tracking`
	 * adds space between glyphs.
	 */
	void text(float x, float y, const char* s, font_t font, float size, rgb_t c,
		align_t align = align_t::left, float tracking = 0.f, float a = 1.f);
	/** Like text(), with the colour fading from `top` to `bottom` over the
	 * text height. */
	void text_gradient(float x, float y, const char* s, font_t font, float size,
		rgb_t top, rgb_t bottom, align_t align = align_t::left,
		float tracking = 0.f, float a = 1.f);
	float text_width(
		const char* s, font_t font, float size, float tracking = 0.f) const;
	/** Soft glow behind text of the same geometry. */
	void text_glow(float x, float y, const char* s, font_t font, float size,
		rgb_t c, float radius, float strength, align_t align = align_t::left,
		float tracking = 0.f);

	/** Restricts drawing to a rectangle until clip_reset(). */
	void clip(float x, float y, float w, float h);
	void clip_reset();

	struct impl_t;

private:
	std::unique_ptr<impl_t> m;
};

} // namespace rvx::ui
