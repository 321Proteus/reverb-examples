/**
 * @file pump.cpp
 * @brief Pump: LV2 stereo compressor with a noise gate, an optional
 * sidechain key, lookahead (reported as latency) and a release time that can
 * follow the host tempo (time:Position).
 *
 * The binary exports lv2_descriptor only. It requires urid:map,
 * options:options and buf-size:boundedBlockLength, logs through log:log and
 * returns options:interface from extension_data. The UI asks for the synced
 * release time with patch:Get and gets it back as patch:Set on the notify
 * port.
 */
#include "pump_ports.h"

#include "rvx/dsp.h"
#include "rvx/lv2_glue.h"

#include <lv2/atom/forge.h>
#include <lv2/atom/util.h>
#include <lv2/core/lv2.h>
#include <lv2/log/log.h>
#include <lv2/log/logger.h>
#include <lv2/options/options.h>
#include <lv2/patch/patch.h>
#include <lv2/time/time.h>
#include <lv2/urid/urid.h>

#include <algorithm>
#include <cmath>
#include <new>
#include <vector>

namespace rvx::pump {

namespace {

/** URIDs Pump uses, mapped once at instantiate. */
struct uris_t {
	lv2::number_types_t num;
	LV2_URID atom_object, atom_blank, atom_urid;
	LV2_URID time_position, time_bpm, time_speed;
	LV2_URID patch_get, patch_set, patch_property, patch_value;
	LV2_URID release_time, tempo;
	LV2_URID param_sample_rate, max_block;

	void map(LV2_URID_Map* m) {
		auto u = [m](const char* uri) { return m->map(m->handle, uri); };
		num.map(m);
		atom_object = u(LV2_ATOM__Object);
		atom_blank = u(LV2_ATOM__Blank);
		atom_urid = u(LV2_ATOM__URID);
		time_position = u(LV2_TIME__Position);
		time_bpm = u(LV2_TIME__beatsPerMinute);
		time_speed = u(LV2_TIME__speed);
		patch_get = u(LV2_PATCH__Get);
		patch_set = u(LV2_PATCH__Set);
		patch_property = u(LV2_PATCH__property);
		patch_value = u(LV2_PATCH__value);
		release_time = u(PUMP__releaseTime);
		tempo = u(PUMP__tempo);
		param_sample_rate = u(LV2_PARAMETERS__sampleRate);
		max_block = u(LV2_BUF_SIZE__maxBlockLength);
	}
};

/** Longest lookahead in ms (the lv2:maximum of the lookahead port). */
constexpr float max_lookahead_ms = 5.f;

/** One Pump instance. */
struct pump_t {
	// Ports
	const float* in[2] = {};
	const float* side[2] = {};
	float* out[2] = {};
	const LV2_Atom_Sequence* control = nullptr;
	LV2_Atom_Sequence* notify = nullptr;
	const float* params[p_reduction - p_threshold] = {};
	float* reduction = nullptr;
	float* level = nullptr;
	float* latency = nullptr;
	float* envelope = nullptr;

	// Host
	LV2_URID_Map* map = nullptr;
	LV2_Log_Logger logger = {};
	uris_t uris = {};
	LV2_Atom_Forge forge = {};
	double rate = 48000.0;
	float rate_option = 0.f; ///< what options:interface get returns
	std::uint32_t max_block = 0;

	// DSP
	std::vector<float> key;	 ///< detector input, max_block frames
	std::vector<float> gain; ///< gain per frame, max_block frames
	std::vector<float> delay[2];
	std::uint32_t delay_pos = 0;
	float env_db = -120.f;
	float gate = 1.f;
	float meter_reduction = 0.f, meter_level = -60.f;

	// Tempo sync
	float bpm = 120.f;
	float sent_release = -1.f, sent_bpm = -1.f;
	bool ui_asked = false;

	float param(port_t p) const { return *params[p - p_threshold]; }

	/** (Re)allocates for the rate and block size; not realtime. */
	void allocate() {
		key.assign(max_block, 0.f);
		gain.assign(max_block, 1.f);
		const std::size_t n =
			std::size_t(std::ceil(max_lookahead_ms * 0.001 * rate)) + 1;
		for (auto& d : delay)
			d.assign(n, 0.f);
		delay_pos = 0;
	}

	void reset() {
		for (auto& d : delay)
			std::fill(d.begin(), d.end(), 0.f);
		env_db = -120.f;
		gate = 1.f;
		meter_reduction = 0.f;
		meter_level = -60.f;
	}

	/** Release time in ms: the port's, or the synced note length. */
	float release_ms() const {
		const int s = std::clamp(int(param(p_sync)), 0, 4);
		if (s == 0) return param(p_release);
		return sync_beats[s] * 60000.f / bpm;
	}

	void read_position(const LV2_Atom_Object* obj) {
		const LV2_Atom* bpm_atom = nullptr;
		lv2_atom_object_get(obj, uris.time_bpm, &bpm_atom, 0);
		double v;
		if (bpm_atom &&
			uris.num.read(bpm_atom->type, bpm_atom->size, bpm_atom + 1, &v) &&
			v > 1.0)
			bpm = float(v);
	}

	/** patch:Set <property> <float value> on the notify port. */
	void send_float(LV2_URID property, float value) {
		LV2_Atom_Forge_Frame frame;
		if (!lv2_atom_forge_frame_time(&forge, 0)) return;
		lv2_atom_forge_object(&forge, &frame, 0, uris.patch_set);
		lv2_atom_forge_key(&forge, uris.patch_property);
		lv2_atom_forge_urid(&forge, property);
		lv2_atom_forge_key(&forge, uris.patch_value);
		lv2_atom_forge_float(&forge, value);
		lv2_atom_forge_pop(&forge, &frame);
	}

	void run_events() {
		if (!control) return;
		LV2_ATOM_SEQUENCE_FOREACH(control, ev) {
			if (!lv2_atom_forge_is_object_type(&forge, ev->body.type)) continue;
			const auto* obj = (const LV2_Atom_Object*)&ev->body;
			if (obj->body.otype == uris.time_position) read_position(obj);
			else if (obj->body.otype == uris.patch_get)
				ui_asked = true;
		}
	}

	/** Detector, gain computer and gate for `n` frames into gain[]. */
	void compute_gain(std::uint32_t n, float& peak_reduction) {
		const float thr = param(p_threshold);
		const float ratio = std::max(1.f, param(p_ratio));
		const float gate_thr = param(p_gate);
		const bool gate_on = gate_thr > -89.9f;
		const float fs = float(rate);
		const float att = std::exp(-1.f / (0.001f * param(p_attack) * fs));
		const float rel = std::exp(-1.f / (0.001f * release_ms() * fs));
		const float gate_open = std::exp(-1.f / (0.0005f * fs));
		const float gate_close = std::exp(-1.f / (0.05f * fs));
		const float knee = 6.f;
		const float slope = 1.f / ratio - 1.f;

		for (std::uint32_t i = 0; i < n; ++i) {
			const float x_db = 20.f * std::log10(key[i] + 1e-9f);
			const float a = x_db > env_db ? att : rel;
			env_db = x_db + (env_db - x_db) * a;

			const float over = env_db - thr;
			float gr = 0.f;
			if (2.f * over > knee) gr = slope * over;
			else if (2.f * over > -knee) {
				const float k = over + knee * 0.5f;
				gr = slope * k * k / (2.f * knee);
			}

			const float target = !gate_on || env_db > gate_thr ? 1.f : 0.f;
			gate = target +
				   (gate - target) * (target > gate ? gate_open : gate_close);

			gain[i] = dsp::db_to_gain(gr) * gate;
			peak_reduction = std::max(peak_reduction, -gr);
		}
	}

	void run(std::uint32_t frames) {
		// The notify port's capacity is its atom size as the host gives it
		const std::uint32_t capacity = notify ? notify->atom.size : 0;
		if (notify) {
			lv2_atom_forge_set_buffer(&forge, (std::uint8_t*)notify, capacity);
			LV2_Atom_Forge_Frame seq;
			lv2_atom_forge_sequence_head(&forge, &seq, 0);
			run_events();
			const float r = release_ms();
			if (ui_asked || std::fabs(r - sent_release) > 0.01f ||
				bpm != sent_bpm) {
				send_float(uris.release_time, r);
				send_float(uris.tempo, bpm);
				sent_release = r;
				sent_bpm = bpm;
				ui_asked = false;
			}
			lv2_atom_forge_pop(&forge, &seq);
		} else
			run_events();

		const float makeup = dsp::db_to_gain(param(p_makeup));
		const bool use_side = param(p_sidechain) > 0.5f;
		const std::uint32_t look = std::min<std::uint32_t>(
			std::uint32_t(std::lround(param(p_lookahead) * 0.001 * rate)),
			std::uint32_t(delay[0].size() - 1));
		if (latency) *latency = float(look);

		float peak_reduction = 0.f, peak_out = 0.f;
		const std::size_t len = delay[0].size();
		// boundedBlockLength: frames <= max_block, but stay safe in chunks
		for (std::uint32_t done = 0; done < frames;) {
			const std::uint32_t n = std::min(frames - done, max_block);
			const float* const* k = use_side && side[0] && side[1] ? side : in;
			for (std::uint32_t i = 0; i < n; ++i)
				key[i] = std::max(
					std::fabs(k[0][done + i]), std::fabs(k[1][done + i]));
			compute_gain(n, peak_reduction);

			for (std::uint32_t i = 0; i < n; ++i) {
				const std::uint32_t f = done + i;
				const std::uint32_t rd =
					std::uint32_t((delay_pos + len - look) % len);
				const float g = gain[i];
				for (int c = 0; c < 2; ++c) {
					delay[c][delay_pos] = in[c][f];
					const float y = delay[c][rd] * g * makeup;
					out[c][f] = y;
					peak_out = std::max(peak_out, std::fabs(y));
				}
				if (envelope) envelope[f] = g;
				delay_pos = std::uint32_t((delay_pos + 1) % len);
			}
			done += n;
		}

		// Meters: instant attack, about 20 dB/s fall
		const float fall = 20.f * float(frames) / float(rate);
		meter_reduction = std::max(peak_reduction, meter_reduction - fall);
		const float out_db = 20.f * std::log10(peak_out + 1e-9f);
		meter_level =
			std::clamp(std::max(out_db, meter_level - fall), -60.f, 6.f);
		if (reduction) *reduction = std::min(meter_reduction, 24.f);
		if (level) *level = meter_level;
	}
};

// ---- LV2_Descriptor

LV2_Handle instantiate(const LV2_Descriptor* descriptor, double rate,
	const char* bundle_path, const LV2_Feature* const* features) {
	auto* map = (LV2_URID_Map*)lv2::find_feature(features, LV2_URID__map);
	auto* log = (LV2_Log_Log*)lv2::find_feature(features, LV2_LOG__log);
	auto* opts = (const LV2_Options_Option*)lv2::find_feature(
		features, LV2_OPTIONS__options);

	LV2_Log_Logger logger = {};
	lv2_log_logger_init(&logger, map, log);
	if (!map) {
		lv2_log_error(&logger, "Pump: the host gives no urid:map\n");
		return nullptr;
	}
	if (!lv2::has_feature(features, LV2_BUF_SIZE__boundedBlockLength)) {
		lv2_log_error(&logger, "Pump: blocks must be bounded "
							   "(buf-size:boundedBlockLength)\n");
		return nullptr;
	}

	auto* self = new (std::nothrow) pump_t;
	if (!self) return nullptr;
	self->map = map;
	self->logger = logger;
	self->uris.map(map);
	lv2_atom_forge_init(&self->forge, map);

	lv2::host_options_t o;
	o.read(opts, map, self->uris.num);
	if (o.max_block <= 0) {
		lv2_log_error(&logger, "Pump: options:options has no "
							   "buf-size:maxBlockLength\n");
		delete self;
		return nullptr;
	}
	self->max_block = std::uint32_t(o.max_block);
	self->rate = rate;
	if (o.sample_rate > 0 && std::fabs(o.sample_rate - rate) > 0.5)
		lv2_log_warning(&logger,
			"Pump: parameters:sampleRate %g differs from instantiate's %g, "
			"using %g\n",
			o.sample_rate, rate, rate);
	self->rate_option = float(rate);
	self->allocate();
	lv2_log_note(&logger, "Pump: %g Hz, blocks up to %u frames, %s\n", rate,
		self->max_block, bundle_path);
	return self;
}

void connect_port(LV2_Handle h, std::uint32_t port, void* data) {
	auto* self = (pump_t*)h;
	switch (port) {
	case p_in_l:	  self->in[0] = (const float*)data; break;
	case p_in_r:	  self->in[1] = (const float*)data; break;
	case p_side_l:	  self->side[0] = (const float*)data; break;
	case p_side_r:	  self->side[1] = (const float*)data; break;
	case p_out_l:	  self->out[0] = (float*)data; break;
	case p_out_r:	  self->out[1] = (float*)data; break;
	case p_control:	  self->control = (const LV2_Atom_Sequence*)data; break;
	case p_notify:	  self->notify = (LV2_Atom_Sequence*)data; break;
	case p_reduction: self->reduction = (float*)data; break;
	case p_level:	  self->level = (float*)data; break;
	case p_latency:	  self->latency = (float*)data; break;
	case p_envelope:  self->envelope = (float*)data; break;
	default:
		if (port >= p_threshold && port < p_reduction)
			self->params[port - p_threshold] = (const float*)data;
	}
}

void activate(LV2_Handle h) {
	auto* self = (pump_t*)h;
	self->reset();
	self->sent_release = self->sent_bpm = -1.f; // tell the UI again
}

void run(LV2_Handle h, std::uint32_t frames) { ((pump_t*)h)->run(frames); }

void deactivate(LV2_Handle) {}

void cleanup(LV2_Handle h) { delete (pump_t*)h; }

// ---- options:interface

std::uint32_t options_get(LV2_Handle h, LV2_Options_Option* options) {
	auto* self = (pump_t*)h;
	std::uint32_t status = LV2_OPTIONS_SUCCESS;
	for (LV2_Options_Option* o = options; o->key; ++o) {
		if (o->context != LV2_OPTIONS_INSTANCE) {
			status |= LV2_OPTIONS_ERR_BAD_SUBJECT;
		} else if (o->key == self->uris.param_sample_rate) {
			o->size = sizeof(float);
			o->type = self->uris.num.atom_float;
			o->value = &self->rate_option;
		} else
			status |= LV2_OPTIONS_ERR_BAD_KEY;
	}
	return status;
}

std::uint32_t options_set(LV2_Handle h, const LV2_Options_Option* options) {
	auto* self = (pump_t*)h;
	std::uint32_t status = LV2_OPTIONS_SUCCESS;
	for (const LV2_Options_Option* o = options; o->key; ++o) {
		double v;
		if (o->key != self->uris.max_block &&
			o->key != self->uris.param_sample_rate) {
			status |= LV2_OPTIONS_ERR_BAD_KEY;
		} else if (!self->uris.num.read(o->type, o->size, o->value, &v) ||
				   v <= 0) {
			status |= LV2_OPTIONS_ERR_BAD_VALUE;
		} else if (o->key == self->uris.max_block) {
			// Instantiation class: nothing runs, so buffers may grow here
			self->max_block = std::uint32_t(v);
			self->allocate();
			lv2_log_note(&self->logger, "Pump: blocks now up to %u frames\n",
				self->max_block);
		} else {
			self->rate = v;
			self->rate_option = float(v);
			self->allocate();
			lv2_log_note(&self->logger, "Pump: sample rate now %g Hz\n", v);
		}
	}
	return status;
}

const LV2_Options_Interface options_interface = { options_get, options_set };

const void* extension_data(const char* uri) {
	if (!std::strcmp(uri, LV2_OPTIONS__interface)) return &options_interface;
	return nullptr;
}

const LV2_Descriptor descriptor = {
	PUMP_URI,
	instantiate,
	connect_port,
	activate,
	run,
	deactivate,
	cleanup,
	extension_data,
};

} // namespace

} // namespace rvx::pump

LV2_SYMBOL_EXPORT const LV2_Descriptor* lv2_descriptor(std::uint32_t index) {
	return index == 0 ? &rvx::pump::descriptor : nullptr;
}
