/**
 * @file kit.cpp
 * @brief Synthesis of Thump's drums: a pitch-swept sine kick, a tone plus
 * noise snare, a three-burst band-passed noise clap and a six-oscillator
 * metallic hat. Crunch saturates and bit-reduces them, Metal ring-modulates
 * them.
 */
#include "kit.h"

#include "rvx/dsp.h"

#include <algorithm>
#include <cmath>

namespace rvx::thump {

namespace {

using dsp::pi;

/** RBJ band-pass (constant skirt gain), direct form I. */
struct bandpass_t {
	float b0 = 0, b2 = 0, a1 = 0, a2 = 0;
	float x1 = 0, x2 = 0, y1 = 0, y2 = 0;

	void set(float hz, float q, float rate) {
		const float w = 2.f * pi * hz / rate;
		const float alpha = std::sin(w) / (2.f * q);
		const float a0 = 1.f + alpha;
		b0 = alpha / a0;
		b2 = -alpha / a0;
		a1 = -2.f * std::cos(w) / a0;
		a2 = (1.f - alpha) / a0;
	}
	float next(float x) {
		const float y = b0 * x + b2 * x2 - a1 * y1 - a2 * y2;
		x2 = x1;
		x1 = x;
		y2 = y1;
		y1 = y;
		return y;
	}
};

/** One-pole high-pass. */
struct highpass_t {
	float a = 0, x1 = 0, y1 = 0;
	void set(float hz, float rate) { a = std::exp(-2.f * pi * hz / rate); }
	float next(float x) {
		y1 = a * (y1 + x - x1);
		x1 = x;
		return y1;
	}
};

struct ctx_t {
	int kit;
	float tune; ///< frequency ratio
	float decay;
	float rate;
	dsp::noise_t noise;
};

void kick(ctx_t& c, std::vector<float>& out) {
	out.resize(std::size_t(0.6f * c.decay * c.rate));
	float phase = 0.f;
	for (std::size_t i = 0; i < out.size(); ++i) {
		const float t = float(i) / c.rate;
		const float sweep = 1.f + 2.5f * std::exp(-t / 0.04f);
		float f = 48.f * c.tune * sweep;
		if (c.kit == 2) f *= 1.f + 0.3f * std::sin(2.f * pi * 92.f * t);
		phase += 2.f * pi * f / c.rate;
		const float body = std::sin(phase) * std::exp(-t / (0.28f * c.decay));
		const float click = c.noise.next() * std::exp(-t / 0.003f) * 0.3f;
		out[i] = body + click;
	}
}

void snare(ctx_t& c, std::vector<float>& out) {
	out.resize(std::size_t(0.4f * c.decay * c.rate));
	highpass_t hp;
	hp.set(1800.f, c.rate);
	float phase = 0.f;
	for (std::size_t i = 0; i < out.size(); ++i) {
		const float t = float(i) / c.rate;
		phase += 2.f * pi * 185.f * c.tune / c.rate;
		const float tone =
			std::sin(phase) * std::exp(-t / (0.06f * c.decay)) * 0.5f;
		const float rattle =
			hp.next(c.noise.next()) * std::exp(-t / (0.12f * c.decay)) * 0.8f;
		out[i] = tone + rattle;
	}
}

void clap(ctx_t& c, std::vector<float>& out) {
	out.resize(std::size_t(0.5f * c.decay * c.rate));
	bandpass_t bp;
	bp.set(1200.f * c.tune, 1.4f, c.rate);
	for (std::size_t i = 0; i < out.size(); ++i) {
		const float t = float(i) / c.rate;
		float env = 0.f;
		for (int b = 0; b < 3; ++b) {
			const float tb = t - 0.011f * float(b);
			if (tb >= 0.f) env = std::max(env, std::exp(-tb / 0.006f));
		}
		if (t > 0.03f)
			env = std::max(
				env, 0.6f * std::exp(-(t - 0.03f) / (0.15f * c.decay)));
		out[i] = bp.next(c.noise.next()) * env * 3.f;
	}
}

void hat(ctx_t& c, std::vector<float>& out) {
	const float open = c.kit == 2 ? 0.3f : 0.045f;
	out.resize(std::size_t(std::max(0.12f, 3.f * open) * c.decay * c.rate));
	const float hz[6] = { 205.3f, 304.4f, 369.6f, 522.7f, 540.f, 800.f };
	float phase[6] = {};
	highpass_t hp1, hp2;
	hp1.set(7000.f, c.rate);
	hp2.set(7000.f, c.rate);
	for (std::size_t i = 0; i < out.size(); ++i) {
		const float t = float(i) / c.rate;
		float sum = 0.f;
		for (int k = 0; k < 6; ++k) {
			phase[k] += hz[k] * c.tune / c.rate;
			phase[k] -= std::floor(phase[k]);
			sum += phase[k] < 0.5f ? 1.f : -1.f;
		}
		const float env = std::exp(-t / (open * c.decay));
		out[i] = hp2.next(hp1.next(sum / 6.f)) * env * 1.5f;
	}
}

/** The kit's character: Crunch drives and bit-reduces, Metal ring-modulates. */
void character(const ctx_t& c, int d, std::vector<float>& out) {
	if (c.kit == 1) {
		for (float& x : out)
			x = std::round(std::tanh(3.f * x) * 24.f) / 24.f;
	} else if (c.kit == 2 && d != d_kick) {
		const float ring = (d == d_hat ? 2200.f : 620.f) * c.tune;
		for (std::size_t i = 0; i < out.size(); ++i)
			out[i] *=
				0.4f + 0.6f * std::sin(2.f * pi * ring * float(i) / c.rate);
	}
}

/** Scales to a 0.9 peak and fades the last 5 ms. */
void finish(std::vector<float>& out, float rate) {
	float peak = 0.f;
	for (float x : out)
		peak = std::max(peak, std::fabs(x));
	const float g = peak > 0.f ? 0.9f / peak : 0.f;
	const std::size_t fade = std::min(out.size(), std::size_t(0.005f * rate));
	for (std::size_t i = 0; i < out.size(); ++i) {
		const std::size_t left = out.size() - i;
		out[i] *= g * (left < fade ? float(left) / float(fade) : 1.f);
	}
}

} // namespace

kit_t* render_kit(int kit, float tune, float decay, double rate) {
	auto* k = new kit_t;
	k->kit = kit;
	k->tune = tune;
	k->decay = decay;
	k->rate = rate;
	ctx_t c{ kit, std::pow(2.f, tune / 12.f), decay, float(rate), {} };
	kick(c, k->drum[d_kick]);
	snare(c, k->drum[d_snare]);
	clap(c, k->drum[d_clap]);
	hat(c, k->drum[d_hat]);
	for (int d = 0; d < num_drums; ++d) {
		character(c, d, k->drum[d]);
		finish(k->drum[d], float(rate));
	}
	return k;
}

} // namespace rvx::thump
