/**
 * @file buzz_params.h
 * @brief Buzz parameter indices and value mappings, shared by the DSP and the
 * skin (no SDK dependency).
 */
#pragma once

#include <cmath>

namespace rvx::buzz {

/** @brief Parameter indices. */
enum param_t {
	p_noise,
	p_filter,
	p_cutoff,
	p_res,
	p_track,
	p_release,
	num_params
};

/** @brief Noise colours. */
enum noise_kind_t { noise_white, noise_pink, noise_brown };
/** @brief Filter responses. */
enum filter_kind_t { filter_lp, filter_bp, filter_hp };

/** @brief Index of option @p v of a parameter with @p steps options. */
inline int option_of(float v, int steps) {
	int i = (int)(v * (float)(steps - 1) + 0.5f);
	return i < 0 ? 0 : (i >= steps ? steps - 1 : i);
}

/** @brief Cutoff 0..1 to the base frequency at middle C (40 Hz..12 kHz). */
inline float cutoff_hz(float v) { return 40.f * std::pow(300.f, v); }
/** @brief Resonance 0..1 to the SVF damping k = 1/Q (Q 0.5 .. 20). */
inline float damping(float res) { return 2.f * std::pow(0.025f, res); }
/** @brief Release 0..1 to seconds (10 ms..3 s, exponential). */
inline float release_s(float v) { return 0.01f * std::pow(300.f, v); }
/** @brief Cutoff of a voice: the base frequency tracked along the keyboard. */
inline float tracked_hz(float base, float note, float track) {
	return base * std::pow(2.f, (note - 60.f) / 12.f * track);
}

} // namespace rvx::buzz
