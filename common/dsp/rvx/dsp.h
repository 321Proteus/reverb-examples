/**
 * @file dsp.h
 * @brief Tiny header-only DSP helpers shared by the examples.
 */
#pragma once

#include <cmath>
#include <cstdint>

namespace rvx::dsp {

constexpr float pi = 3.14159265358979f;

inline float clamp(float x, float lo, float hi) {
	return x < lo ? lo : (x > hi ? hi : x);
}

inline float db_to_gain(float db) { return std::pow(10.f, db / 20.f); }

inline float note_to_hz(float note) {
	return 440.f * std::pow(2.f, (note - 69.f) / 12.f);
}

/** One-pole parameter smoother (about 10 ms). */
struct smoother_t {
	float value = 0.f, target = 0.f, coeff = 0.f;

	void reset(float sample_rate, float v, float ms = 10.f) {
		coeff = std::exp(-1.f / (0.001f * ms * sample_rate));
		value = target = v;
	}
	float next() { return value = target + (value - target) * coeff; }
};

/** Linear attack, exponential release envelope. */
struct ar_env_t {
	enum stage_t { idle, attack, sustain, release };
	stage_t stage = idle;
	float level = 0.f, attack_step = 1.f, release_coeff = 0.f;

	void set(float sample_rate, float attack_s, float release_s) {
		attack_step = 1.f / (attack_s * sample_rate + 1.f);
		release_coeff = std::exp(-1.f / (release_s * sample_rate + 1.f));
	}
	void gate_on() { stage = attack; }
	void gate_off() {
		if (stage != idle) stage = release;
	}
	bool active() const { return stage != idle; }
	float next() {
		switch (stage) {
		case idle: return 0.f;
		case attack:
			level += attack_step;
			if (level >= 1.f) level = 1.f, stage = sustain;
			break;
		case sustain: break;
		case release:
			level *= release_coeff;
			if (level < 1e-4f) level = 0.f, stage = idle;
			break;
		}
		return level;
	}
};

/** xorshift32 white noise in [-1, 1). */
struct noise_t {
	std::uint32_t state = 0x9E3779B9u;
	float next() {
		state ^= state << 13;
		state ^= state >> 17;
		state ^= state << 5;
		return (float)(std::int32_t)state * (1.f / 2147483648.f);
	}
};

} // namespace rvx::dsp
