/**
 * @file font_line.h
 * @brief The stroked vector font (font_t::line): glyphs are polylines on a
 * grid where the cap height is 10 units (baseline y = 10, x-height top y = 3,
 * descenders to y = 13), drawn with round-capped strokes at any size.
 *
 * Glyphs are written in a tiny path language, parsed once on first use:
 *   m x,y                  start a new stroke at a point
 *   n                      start an empty stroke (an arc follows)
 *   l x,y                  line to
 *   a cx,cy,rx,ry,a0,a1    elliptical arc (degrees, 0 = east, clockwise on
 *                          screen, a0 > a1 runs the other way); joined to the
 *                          current point with a line
 * A stroke of two equal points is a dot.
 */
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>

namespace rvx::ui::detail {

/** Horizontal gap between glyph cells, in grid units. */
constexpr float line_gap = 3.2f;
constexpr float line_cap = 10.f;

struct line_pt_t {
	float x, y;
};

struct line_glyph_t {
	float w = 3.f; ///< ink width in units (advance = w + line_gap)
	std::vector<std::vector<line_pt_t>> strokes;
};

struct line_def_t {
	char ch;
	float w;
	const char* path;
};

// clang-format off
inline constexpr line_def_t line_defs[] = {
	{ ' ', 1.f, "" },
	{ 'A', 8.f, "m 0,10 l 4,0 l 8,10 m 1.6,6.6 l 6.4,6.6" },
	{ 'B', 7.f, "m 0,0 l 0,10 m 0,0 l 4,0 a 4,2.5,2.5,2.5,-90,90 l 0,5 m 0,5 l 4.5,5 a 4.5,7.5,2.5,2.5,-90,90 l 0,10" },
	{ 'C', 7.f, "n a 3.5,5,3.5,5,-40,-320" },
	{ 'D', 7.f, "m 0,0 l 0,10 m 0,0 l 3,0 a 3,5,4,5,-90,90 l 0,10" },
	{ 'E', 6.f, "m 6,0 l 0,0 l 0,10 l 6,10 m 0,5 l 5,5" },
	{ 'F', 6.f, "m 6,0 l 0,0 l 0,10 m 0,5 l 5,5" },
	{ 'G', 7.5f, "n a 3.75,5,3.75,5,-40,-360 l 4.2,5" },
	{ 'H', 7.f, "m 0,0 l 0,10 m 7,0 l 7,10 m 0,5 l 7,5" },
	{ 'I', 0.f, "m 0,0 l 0,10" },
	{ 'J', 5.f, "m 5,0 l 5,7 a 2.5,7,2.5,3,0,180" },
	{ 'K', 7.f, "m 0,0 l 0,10 m 7,0 l 0,6.2 m 2.6,4.3 l 7,10" },
	{ 'L', 6.f, "m 0,0 l 0,10 l 6,10" },
	{ 'M', 9.f, "m 0,10 l 0,0 l 4.5,7 l 9,0 l 9,10" },
	{ 'N', 7.f, "m 0,10 l 0,0 l 7,10 l 7,0" },
	{ 'O', 8.f, "m 8,5 a 4,5,4,5,0,360" },
	{ 'P', 7.f, "m 0,10 l 0,0 l 3.5,0 a 3.5,2.75,3,2.75,-90,90 l 0,5.5" },
	{ 'Q', 8.f, "m 8,5 a 4,5,4,5,0,360 m 5.2,7.4 l 8.2,10.6" },
	{ 'R', 7.f, "m 0,10 l 0,0 l 3.5,0 a 3.5,2.75,3,2.75,-90,90 l 0,5.5 m 3.2,5.5 l 7,10" },
	{ 'S', 6.5f, "n a 3.25,2.5,3.1,2.5,-40,-270 a 3.25,7.5,3.1,2.5,-90,140" },
	{ 'T', 7.f, "m 0,0 l 7,0 m 3.5,0 l 3.5,10" },
	{ 'U', 7.f, "m 0,0 l 0,6.5 a 3.5,6.5,3.5,3.5,180,0 l 7,0" },
	{ 'V', 8.f, "m 0,0 l 4,10 l 8,0" },
	{ 'W', 11.f, "m 0,0 l 2.75,10 l 5.5,0 l 8.25,10 l 11,0" },
	{ 'X', 7.f, "m 0,0 l 7,10 m 7,0 l 0,10" },
	{ 'Y', 7.f, "m 0,0 l 3.5,5 l 7,0 m 3.5,5 l 3.5,10" },
	{ 'Z', 7.f, "m 0,0 l 7,0 l 0,10 l 7,10" },

	{ 'a', 5.5f, "m 5.5,6.5 a 2.75,6.5,2.75,3.5,0,360 m 5.5,3 l 5.5,10" },
	{ 'b', 5.5f, "m 0,0 l 0,10 m 5.5,6.5 a 2.75,6.5,2.75,3.5,0,360" },
	{ 'c', 5.5f, "n a 2.75,6.5,2.75,3.5,-40,-320" },
	{ 'd', 5.5f, "m 5.5,0 l 5.5,10 m 5.5,6.5 a 2.75,6.5,2.75,3.5,0,360" },
	{ 'e', 5.5f, "m 0,6.5 l 5.5,6.5 a 2.75,6.5,2.75,3.5,0,-320" },
	{ 'f', 3.6f, "n a 3,2.4,2,1.9,-40,-180 l 1,10 m 0,3.4 l 3.6,3.4" },
	{ 'g', 5.5f, "m 5.5,6.5 a 2.75,6.5,2.75,3.5,0,360 m 5.5,3 l 5.5,11 a 2.75,11,2.75,2,0,155" },
	{ 'h', 5.5f, "m 0,0 l 0,10 m 0,6.5 a 2.75,6.5,2.75,3.5,180,360 l 5.5,10" },
	{ 'i', 0.f, "m 0,3 l 0,10 m 0,0.4 l 0,0.4" },
	{ 'j', 2.f, "m 2,3 l 2,11 a 0,11,2,2,0,150 m 2,0.4 l 2,0.4" },
	{ 'k', 5.f, "m 0,0 l 0,10 m 5,3 l 0,7.2 m 1.9,6 l 5,10" },
	{ 'l', 0.f, "m 0,0 l 0,10" },
	{ 'm', 9.f, "m 0,3 l 0,10 m 0,5.8 a 2.25,5.8,2.25,2.8,180,360 l 4.5,10 m 4.5,5.8 a 6.75,5.8,2.25,2.8,180,360 l 9,10" },
	{ 'n', 5.5f, "m 0,3 l 0,10 m 0,6.5 a 2.75,6.5,2.75,3.5,180,360 l 5.5,10" },
	{ 'o', 5.5f, "m 5.5,6.5 a 2.75,6.5,2.75,3.5,0,360" },
	{ 'p', 5.5f, "m 0,3 l 0,13 m 5.5,6.5 a 2.75,6.5,2.75,3.5,0,360" },
	{ 'q', 5.5f, "m 5.5,3 l 5.5,13 m 5.5,6.5 a 2.75,6.5,2.75,3.5,0,360" },
	{ 'r', 4.2f, "m 0,3 l 0,10 m 0,6.5 a 2.2,6.5,2.2,3.5,180,300" },
	{ 's', 5.f, "n a 2.5,4.75,2.4,1.75,-40,-270 a 2.5,8.25,2.4,1.75,-90,140" },
	{ 't', 4.f, "m 1.5,1 l 1.5,8 a 3.5,8,2,2,180,90 m 0,3.4 l 4,3.4" },
	{ 'u', 5.5f, "m 0,3 l 0,6.5 a 2.75,6.5,2.75,3.5,180,0 m 5.5,3 l 5.5,10" },
	{ 'v', 6.f, "m 0,3 l 3,10 l 6,3" },
	{ 'w', 9.f, "m 0,3 l 2.25,10 l 4.5,3 l 6.75,10 l 9,3" },
	{ 'x', 5.5f, "m 0,3 l 5.5,10 m 5.5,3 l 0,10" },
	{ 'y', 6.f, "m 6,3 l 1.5,13 m 0,3 l 3.3,9" },
	{ 'z', 5.f, "m 0,3 l 5,3 l 0,10 l 5,10" },

	{ '0', 6.5f, "m 6.5,5 a 3.25,5,3.25,5,0,360" },
	{ '1', 2.5f, "m 0,2.6 l 2.5,0 l 2.5,10" },
	{ '2', 6.5f, "n a 3.25,3.3,3.25,3.3,180,385 l 0,10 l 6.5,10" },
	{ '3', 6.f, "n a 3,2.6,2.9,2.6,-155,90 a 3,7.6,3,2.4,-90,155" },
	{ '4', 7.f, "m 5,10 l 5,0 l 0,7 l 7,7" },
	{ '5', 6.f, "m 5.6,0 l 0.8,0 l 0.5,4.6 a 3,6.9,3,3.1,-130,150" },
	{ '6', 6.5f, "n a 3.25,5,3.25,5,-50,-180 l 0,6.5 m 6.5,6.5 a 3.25,6.5,3.25,3.5,0,360" },
	{ '7', 6.5f, "m 0,0 l 6.5,0 l 2.5,10" },
	{ '8', 6.5f, "m 6,2.5 a 3.25,2.5,2.75,2.5,0,360 m 6.5,7.5 a 3.25,7.5,3.25,2.5,0,360" },
	{ '9', 6.5f, "m 6.5,3.5 a 3.25,3.5,3.25,3.5,0,360 m 6.5,3.5 l 6.5,5 a 3.25,5,3.25,5,0,130" },

	{ '.', 0.f, "m 0,10 l 0,10" },
	{ ',', 0.f, "m 0,10 l 0,10 m 0,10.4 l -0.9,12.4" },
	{ ':', 0.f, "m 0,4.4 l 0,4.4 m 0,10 l 0,10" },
	{ ';', 0.f, "m 0,4.4 l 0,4.4 m 0,10 l 0,10 m 0,10.4 l -0.9,12.4" },
	{ '-', 4.f, "m 0,6 l 4,6" },
	{ '+', 6.f, "m 0,6 l 6,6 m 3,3 l 3,9" },
	{ '=', 6.f, "m 0,4.6 l 6,4.6 m 0,7.6 l 6,7.6" },
	{ '_', 6.f, "m 0,11.6 l 6,11.6" },
	{ '/', 5.f, "m 5,0 l 0,10" },
	{ '%', 8.f, "m 7,0 l 1,10 m 3.2,2.4 a 1.7,2.4,1.5,2,0,360 m 7.6,7.6 a 6.1,7.6,1.5,2,0,360" },
	{ '(', 3.f, "m 3,-1.2 a 3,5,3,6.2,-90,-270" },
	{ ')', 3.f, "m 0,-1.2 a 0,5,3,6.2,-90,90" },
	{ '[', 3.f, "m 3,-1 l 0,-1 l 0,11 l 3,11" },
	{ ']', 3.f, "m 0,-1 l 3,-1 l 3,11 l 0,11" },
	{ '|', 0.f, "m 0,-1 l 0,11" },
	{ '\'', 0.f, "m 0,0 l 0,3.4" },
	{ '"', 2.4f, "m 0,0 l 0,3.4 m 2.4,0 l 2.4,3.4" },
	{ '#', 7.f, "m 2.2,1 l 1.2,9 m 6,1 l 5,9 m 0,3.6 l 7,3.6 m 0,6.8 l 7,6.8" },
	{ '!', 0.f, "m 0,0 l 0,6.6 m 0,10 l 0,10" },
	{ '?', 5.8f, "m 0,2.8 a 2.9,2.8,2.9,2.8,180,380 l 2.9,6.2 l 2.9,7.2 m 2.9,10 l 2.9,10" },
	{ '*', 5.f, "m 2.5,1.5 l 2.5,6.5 m 0.3,2.8 l 4.7,5.2 m 4.7,2.8 l 0.3,5.2" },
	{ '<', 5.f, "m 5,2.5 l 0,6 l 5,9.5" },
	{ '>', 5.f, "m 0,2.5 l 5,6 l 0,9.5" },
	{ '~', 6.f, "m 0,6.6 a 1.5,6.6,1.5,1.6,180,360 a 4.5,6.6,1.5,1.6,180,0" },
};
// clang-format on

/** Parses a path of the glyph language into `g`. */
inline void line_parse(const char* p, line_glyph_t& g) {
	std::vector<line_pt_t>* cur = nullptr;
	auto sep = [](char ch) { return ch == ' ' || ch == ',' || ch == ';'; };
	auto add = [&](float x, float y) {
		if (!cur) {
			g.strokes.emplace_back();
			cur = &g.strokes.back();
		}
		cur->push_back({ x, y });
	};
	while (*p) {
		while (*p && sep(*p))
			++p;
		if (!*p) break;
		const char cmd = *p++;
		float v[6] = {};
		int n = 0;
		for (;;) {
			while (*p && sep(*p))
				++p;
			if (!(*p == '-' || *p == '+' || *p == '.' ||
					(*p >= '0' && *p <= '9')))
				break;
			char* end = nullptr;
			const float f = std::strtof(p, &end);
			if (end == p) break;
			p = end;
			if (n < 6) v[n++] = f;
		}
		if (cmd == 'n') {
			g.strokes.emplace_back();
			cur = &g.strokes.back();
		} else if (cmd == 'm') {
			g.strokes.emplace_back();
			cur = &g.strokes.back();
			add(v[0], v[1]);
		} else if (cmd == 'l') {
			add(v[0], v[1]);
		} else if (cmd == 'a') {
			const float span = v[5] - v[4];
			const int steps =
				std::max(2, static_cast<int>(std::ceil(std::fabs(span) / 5.f)));
			constexpr float to_rad = 3.14159265358979f / 180.f;
			for (int i = 0; i <= steps; ++i) {
				const float t = (v[4] + span * static_cast<float>(i) /
											static_cast<float>(steps)) *
								to_rad;
				add(v[0] + v[2] * std::cos(t), v[1] + v[3] * std::sin(t));
			}
		}
	}
}

/** Glyph for `ch`, or a blank cell for characters the font lacks. */
inline const line_glyph_t& line_glyph(unsigned char ch) {
	static const std::vector<line_glyph_t> table = [] {
		std::vector<line_glyph_t> t(256);
		for (line_glyph_t& g : t)
			g.w = 4.f;
		for (const line_def_t& d : line_defs) {
			line_glyph_t& g = t[static_cast<unsigned char>(d.ch)];
			g.w = d.w;
			line_parse(d.path, g);
		}
		return t;
	}();
	return table[ch];
}

} // namespace rvx::ui::detail
