/**
 * @file fuzz_params.h
 * @brief Fuzz parameter indices and value mappings, shared by the DSP and
 * the skin (no SDK dependency).
 */
#pragma once

#include <cmath>

namespace rvx::fuzz {

/** @brief Parameter indices. */
enum param_t { p_drive, p_tone, p_level, p_active, num_params };

/** @brief Drive 0..1 to pre-gain in dB (0..40). */
inline float drive_db(float v) { return 40.f * v; }
/** @brief Tone 0..1 to cut-off in Hz (400 Hz..12 kHz, exponential). */
inline float tone_hz(float v) { return 400.f * std::pow(30.f, v); }
/** @brief Level 0..1 to output gain in dB (-40..+6). */
inline float level_db(float v) { return -40.f + 46.f * v; }

} // namespace rvx::fuzz
