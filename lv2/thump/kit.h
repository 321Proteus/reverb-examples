/**
 * @file kit.h
 * @brief Thump's drum kit: one rendered sample per drum. Rendering allocates
 * and takes a while, so it runs on the LV2 worker (or at instantiate),
 * never in run().
 */
#pragma once

#include "thump_ports.h"

#include <vector>

namespace rvx::thump {

/** The rendered samples of one kit at one tuning, decay and sample rate. */
struct kit_t {
	int kit = 0;
	float tune = 0.f;  ///< semitones
	float decay = 1.f; ///< length factor
	double rate = 0.0;
	std::vector<float> drum[num_drums];

	/** True when the kit was rendered for these settings. */
	bool matches(int k, float t, float d, double r) const {
		return kit == k && tune == t && decay == d && rate == r;
	}
};

/** Renders kit `kit` (0 Analog, 1 Crunch, 2 Metal). Not realtime safe. */
kit_t* render_kit(int kit, float tune, float decay, double rate);

} // namespace rvx::thump
