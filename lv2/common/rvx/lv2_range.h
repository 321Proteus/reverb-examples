/**
 * @file lv2_range.h
 * @brief A control port's range, as its Turtle declares it, and the mapping
 * between its plain values (what LV2 ports carry) and the normalized 0..1
 * values the editor works in. SDK-free: the skins include it too.
 */
#pragma once

#include <cmath>

namespace rvx::lv2 {

/** How a control port's values are spread over its range. */
enum class scale_t {
	linear,
	log,		 ///< port-props:logarithmic
	integer,	 ///< lv2:integer
	toggle,		 ///< lv2:toggled
	enumeration, ///< lv2:integer + lv2:enumeration with lv2:scalePoint
};

/** lv2:minimum, lv2:maximum and lv2:default of a control port. */
struct range_t {
	float min, max, def;
	scale_t scale = scale_t::linear;

	/** Number of values a stepped port can take, else 0 (continuous). */
	int steps() const {
		switch (scale) {
		case scale_t::toggle:	   return 2;
		case scale_t::integer:
		case scale_t::enumeration: return int(max - min) + 1;
		default:				   return 0;
		}
	}

	float clamp(float v) const { return v < min ? min : (v > max ? max : v); }

	float to_norm(float v) const {
		v = clamp(v);
		if (scale == scale_t::log)
			return std::log(v / min) / std::log(max / min);
		return (v - min) / (max - min);
	}

	float from_norm(float n) const {
		n = n < 0.f ? 0.f : (n > 1.f ? 1.f : n);
		if (scale == scale_t::log) return min * std::pow(max / min, n);
		const float v = min + n * (max - min);
		return steps() ? std::round(v) : v;
	}
};

} // namespace rvx::lv2
