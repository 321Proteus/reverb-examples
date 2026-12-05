/**
 * @file thump.cpp
 * @brief Thump: LV2 drum machine. Four synthesized drums played by MIDI
 * notes (sample accurate) and by a 16-step pattern that follows the host
 * transport (time:Position), with swing.
 *
 * The binary exports lv2_lib_descriptor only, which holds two plugins:
 * Thump (stereo, the drums panned) and Thump Mono. It requires urid:map and
 * worker:schedule, uses urid:unmap, log:log and options:options when given,
 * and returns state:interface, worker:interface and options:interface.
 *
 * - The kit (Kit, Tune and Decay) is rendered on the worker: run() notices
 *   the change, end_run() schedules the work, work() renders, work_response()
 *   swaps the kit in and schedules the old one to be freed on the worker.
 * - The pattern and its name are state properties (an atom:Chunk and an
 *   atom:String). The UI edits the pattern with patch:Set and gets it back
 *   with patch:Get on the notify port.
 */
#include "kit.h"
#include "thump_ports.h"

#include "rvx/dsp.h"
#include "rvx/lv2_glue.h"

#include <lv2/atom/forge.h>
#include <lv2/atom/util.h>
#include <lv2/core/lv2.h>
#include <lv2/log/log.h>
#include <lv2/log/logger.h>
#include <lv2/midi/midi.h>
#include <lv2/options/options.h>
#include <lv2/patch/patch.h>
#include <lv2/state/state.h>
#include <lv2/time/time.h>
#include <lv2/urid/urid.h>
#include <lv2/worker/worker.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <new>
#include <string>

namespace rvx::thump {

namespace {

/** URIDs Thump uses, mapped once at instantiate. */
struct uris_t {
	lv2::number_types_t num;
	LV2_URID atom_chunk, atom_string, atom_urid;
	LV2_URID midi_event;
	LV2_URID time_position, time_bar, time_bar_beat, time_beat,
		time_beats_per_bar, time_bpm, time_speed;
	LV2_URID patch_get, patch_set, patch_property, patch_value;
	LV2_URID pattern, pattern_name;
	LV2_URID param_sample_rate;

	void map(LV2_URID_Map* m) {
		auto u = [m](const char* uri) { return m->map(m->handle, uri); };
		num.map(m);
		atom_chunk = u(LV2_ATOM__Chunk);
		atom_string = u(LV2_ATOM__String);
		atom_urid = u(LV2_ATOM__URID);
		midi_event = u(LV2_MIDI__MidiEvent);
		time_position = u(LV2_TIME__Position);
		time_bar = u(LV2_TIME__bar);
		time_bar_beat = u(LV2_TIME__barBeat);
		time_beat = u(LV2_TIME__beat);
		time_beats_per_bar = u(LV2_TIME__beatsPerBar);
		time_bpm = u(LV2_TIME__beatsPerMinute);
		time_speed = u(LV2_TIME__speed);
		patch_get = u(LV2_PATCH__Get);
		patch_set = u(LV2_PATCH__Set);
		patch_property = u(LV2_PATCH__property);
		patch_value = u(LV2_PATCH__value);
		pattern = u(THUMP__pattern);
		pattern_name = u(THUMP__patternName);
		param_sample_rate = u(LV2_PARAMETERS__sampleRate);
	}
};

/** What run() asks the worker to do. */
struct work_t {
	enum kind_t : std::uint32_t { render, free_kit } kind;
	int kit;
	float tune, decay;
	double rate;
	kit_t* old;
};

/** Stereo placement of each drum: left and right gains. */
constexpr float pan[num_drums][2] = { { 1.f, 1.f }, { 1.f, 0.85f },
	{ 0.7f, 1.f }, { 0.75f, 1.f } };

/** One Thump or Thump Mono instance. */
struct thump_t {
	bool mono = false;

	// Ports
	const LV2_Atom_Sequence* control = nullptr;
	LV2_Atom_Sequence* notify = nullptr;
	const float* params[p_step - p_kit] = {};
	float* step = nullptr;
	float* out[2] = {};

	// Host
	LV2_URID_Map* map = nullptr;
	LV2_URID_Unmap* unmap = nullptr;
	LV2_Worker_Schedule* schedule = nullptr;
	LV2_Log_Logger logger = {};
	uris_t uris = {};
	LV2_Atom_Forge forge = {};
	double rate = 48000.0;
	float rate_option = 0.f;

	// Kit and voices
	kit_t* kit = nullptr;
	kit_t* to_free = nullptr; ///< old kit waiting for the worker to free it
	bool rendering = false;	  ///< a render is scheduled or running
	int voice_pos[num_drums];
	float voice_gain[num_drums] = {};
	dsp::smoother_t level;

	// Pattern: run() and the UI change it, save() may read it concurrently
	std::atomic<std::uint8_t> pattern[num_drums][num_steps];
	std::atomic<bool> edited{ false };
	std::atomic<bool> send_pattern{ true };
	char name[64] = {};

	// Transport
	bool rolling = false;
	double beat = 0.0;
	float bpm = 120.f;
	float speed = 0.f;
	std::int64_t next_step = 0;
	int current_step = -1;

	thump_t() {
		std::fill(std::begin(voice_pos), std::end(voice_pos), -1);
		for (int d = 0; d < num_drums; ++d)
			for (int s = 0; s < num_steps; ++s)
				pattern[d][s].store(default_pattern[d][s]);
		std::snprintf(name, sizeof(name), "%s", default_pattern_name);
	}
	~thump_t() {
		delete kit;
		delete to_free;
	}

	float param(port_t p) const { return *params[p - p_kit]; }
	int want_kit() const { return std::clamp(int(param(p_kit) + 0.5f), 0, 2); }
	float want_tune() const {
		return std::clamp(std::round(param(p_tune)), -12.f, 12.f);
	}
	float want_decay() const { return std::clamp(param(p_decay), 0.25f, 2.f); }

	// ---- voices

	void trigger(int drum, float velocity) {
		voice_pos[drum] = 0; // a drum cuts its own tail
		voice_gain[drum] = velocity;
	}

	void play_step(int s) {
		for (int d = 0; d < num_drums; ++d) {
			const int v = pattern[d][s].load(std::memory_order_relaxed);
			if (v) trigger(d, v == 2 ? 1.f : 0.55f);
		}
	}

	/** Beat of step k with swing: odd sixteenths come late. */
	double step_beat(std::int64_t k) const {
		const double swing = std::clamp(param(p_swing), 0.f, 60.f) / 100.0;
		return double(k) * 0.25 + ((k & 1) ? swing * 0.125 : 0.0);
	}

	/** Renders frames [from, to). */
	void render(std::uint32_t from, std::uint32_t to) {
		const bool seq = param(p_sequencer) > 0.5f;
		const double beats_per_frame = bpm / 60.0 / rate * speed;
		level.target = dsp::db_to_gain(param(p_level));
		for (std::uint32_t i = from; i < to; ++i) {
			if (rolling && seq) {
				while (beat >= step_beat(next_step)) {
					current_step = int(next_step % num_steps);
					play_step(current_step);
					++next_step;
				}
			}
			if (rolling) beat += beats_per_frame;

			float l = 0.f, r = 0.f;
			for (int d = 0; d < num_drums; ++d) {
				if (voice_pos[d] < 0) continue;
				const std::vector<float>& smp = kit->drum[d];
				if (std::size_t(voice_pos[d]) >= smp.size()) {
					voice_pos[d] = -1;
					continue;
				}
				const float x =
					smp[std::size_t(voice_pos[d]++)] * voice_gain[d];
				l += x * pan[d][0];
				r += x * pan[d][1];
			}
			const float g = level.next();
			if (mono) out[0][i] = (l + r) * 0.5f * g;
			else {
				out[0][i] = l * g;
				out[1][i] = r * g;
			}
		}
	}

	// ---- events

	void on_midi(const std::uint8_t* msg, std::uint32_t size) {
		if (size < 3 || lv2_midi_message_type(msg) != LV2_MIDI_MSG_NOTE_ON ||
			msg[2] == 0)
			return;
		for (int d = 0; d < num_drums; ++d)
			if (msg[1] == drum_notes[d][0] || msg[1] == drum_notes[d][1])
				trigger(d, float(msg[2]) / 127.f);
	}

	void on_position(const LV2_Atom_Object* obj) {
		const LV2_Atom *bar = nullptr, *bar_beat = nullptr,
					   *beat_atom = nullptr, *per_bar = nullptr,
					   *bpm_atom = nullptr, *speed_atom = nullptr;
		lv2_atom_object_get(obj, uris.time_bar, &bar, uris.time_bar_beat,
			&bar_beat, uris.time_beat, &beat_atom, uris.time_beats_per_bar,
			&per_bar, uris.time_bpm, &bpm_atom, uris.time_speed, &speed_atom,
			0);
		auto num = [this](const LV2_Atom* a, double* v) {
			return a && uris.num.read(a->type, a->size, a + 1, v);
		};
		double v;
		if (num(bpm_atom, &v) && v > 1.0) bpm = float(v);
		if (num(speed_atom, &v)) speed = float(v);

		double pos;
		bool have_pos = false;
		if (num(bar_beat, &pos)) {
			double b = 0.0, n = 4.0;
			if (num(bar, &b) && num(per_bar, &n)) pos += b * n;
			have_pos = true;
		} else if (num(beat_atom, &pos))
			have_pos = true;

		const bool was_rolling = rolling;
		rolling = speed != 0.f;
		// Relocate on a jump or a start, not on every report of where we are
		if (have_pos && (!was_rolling || std::fabs(pos - beat) > 0.01)) {
			beat = pos;
			std::int64_t k = std::int64_t(std::floor(pos * 4.0));
			if (step_beat(k) < pos - 1e-9) ++k;
			next_step = k;
		}
		if (!rolling) current_step = -1;
	}

	void on_patch_set(const LV2_Atom_Object* obj) {
		const LV2_Atom *property = nullptr, *value = nullptr;
		lv2_atom_object_get(
			obj, uris.patch_property, &property, uris.patch_value, &value, 0);
		if (!property || property->type != uris.atom_urid || !value) return;
		const LV2_URID key = ((const LV2_Atom_URID*)property)->body;
		if (key == uris.pattern && value->type == uris.atom_chunk &&
			value->size == num_drums * num_steps) {
			set_pattern((const std::uint8_t*)(value + 1));
			edited = true;
			send_pattern = true;
		} else if (unmap) {
			// Trace is the one log type that may be used in run()
			lv2_log_trace(&logger, "Thump: no property %s to set\n",
				unmap->unmap(unmap->handle, key));
		}
	}

	void set_pattern(const std::uint8_t* cells) {
		for (int d = 0; d < num_drums; ++d)
			for (int s = 0; s < num_steps; ++s)
				pattern[d][s].store(
					std::min<std::uint8_t>(cells[d * num_steps + s], 2),
					std::memory_order_relaxed);
	}

	void get_pattern(std::uint8_t* cells) const {
		for (int d = 0; d < num_drums; ++d)
			for (int s = 0; s < num_steps; ++s)
				cells[d * num_steps + s] =
					pattern[d][s].load(std::memory_order_relaxed);
	}

	const char* pattern_name() const {
		return edited ? edited_pattern_name : name;
	}

	/** patch:Set of the pattern and of its name, to the notify port. */
	void notify_pattern() {
		std::uint8_t cells[num_drums * num_steps];
		get_pattern(cells);
		LV2_Atom_Forge_Frame frame;
		if (!lv2_atom_forge_frame_time(&forge, 0)) return;
		lv2_atom_forge_object(&forge, &frame, 0, uris.patch_set);
		lv2_atom_forge_key(&forge, uris.patch_property);
		lv2_atom_forge_urid(&forge, uris.pattern);
		lv2_atom_forge_key(&forge, uris.patch_value);
		lv2_atom_forge_atom(&forge, sizeof(cells), uris.atom_chunk);
		lv2_atom_forge_write(&forge, cells, sizeof(cells));
		lv2_atom_forge_pop(&forge, &frame);

		const char* n = pattern_name();
		if (!lv2_atom_forge_frame_time(&forge, 0)) return;
		lv2_atom_forge_object(&forge, &frame, 0, uris.patch_set);
		lv2_atom_forge_key(&forge, uris.patch_property);
		lv2_atom_forge_urid(&forge, uris.pattern_name);
		lv2_atom_forge_key(&forge, uris.patch_value);
		lv2_atom_forge_string(&forge, n, std::uint32_t(std::strlen(n)));
		lv2_atom_forge_pop(&forge, &frame);
		send_pattern = false;
	}

	void run(std::uint32_t frames) {
		LV2_Atom_Forge_Frame seq;
		if (notify) {
			lv2_atom_forge_set_buffer(
				&forge, (std::uint8_t*)notify, notify->atom.size);
			lv2_atom_forge_sequence_head(&forge, &seq, 0);
		}

		std::uint32_t done = 0;
		if (control) {
			LV2_ATOM_SEQUENCE_FOREACH(control, ev) {
				const std::uint32_t at =
					std::min(std::uint32_t(ev->time.frames), frames);
				if (at > done) render(done, at);
				done = std::max(done, at);

				if (ev->body.type == uris.midi_event) {
					on_midi((const std::uint8_t*)(ev + 1), ev->body.size);
					continue;
				}
				if (!lv2_atom_forge_is_object_type(&forge, ev->body.type))
					continue;
				const auto* obj = (const LV2_Atom_Object*)&ev->body;
				if (obj->body.otype == uris.time_position) on_position(obj);
				else if (obj->body.otype == uris.patch_get)
					send_pattern = true;
				else if (obj->body.otype == uris.patch_set)
					on_patch_set(obj);
			}
		}
		if (done < frames) render(done, frames);

		if (step) *step = float(current_step);
		if (notify) {
			if (send_pattern) notify_pattern();
			lv2_atom_forge_pop(&forge, &seq);
		}
	}

	/** end_run: asks the worker for a new kit or to free the old one. */
	void end_run() {
		if (to_free) {
			const work_t w{ work_t::free_kit, 0, 0.f, 0.f, 0.0, to_free };
			if (schedule->schedule_work(schedule->handle, sizeof(w), &w) ==
				LV2_WORKER_SUCCESS)
				to_free = nullptr;
		}
		if (rendering ||
			kit->matches(want_kit(), want_tune(), want_decay(), rate))
			return;
		const work_t w{ work_t::render, want_kit(), want_tune(), want_decay(),
			rate, nullptr };
		rendering = schedule->schedule_work(schedule->handle, sizeof(w), &w) ==
					LV2_WORKER_SUCCESS;
	}

	/** work_response: the new kit replaces the playing one. */
	void swap_kit(kit_t* fresh) {
		if (to_free) delete fresh; // can't happen: one render at a time
		else {
			to_free = kit;
			kit = fresh;
		}
		rendering = false;
	}
};

// ---- LV2_Descriptor (shared by both plugins)

LV2_Handle instantiate(const LV2_Descriptor* descriptor, double rate,
	const char* bundle_path, const LV2_Feature* const* features) {
	auto* map = (LV2_URID_Map*)lv2::find_feature(features, LV2_URID__map);
	auto* log = (LV2_Log_Log*)lv2::find_feature(features, LV2_LOG__log);
	auto* schedule =
		(LV2_Worker_Schedule*)lv2::find_feature(features, LV2_WORKER__schedule);
	LV2_Log_Logger logger = {};
	lv2_log_logger_init(&logger, map, log);
	if (!map || !schedule) {
		lv2_log_error(&logger, "Thump: the host gives no %s\n",
			map ? "worker:schedule" : "urid:map");
		return nullptr;
	}

	auto* self = new (std::nothrow) thump_t;
	if (!self) return nullptr;
	self->mono = !std::strcmp(descriptor->URI, THUMP_MONO_URI);
	self->map = map;
	self->unmap = (LV2_URID_Unmap*)lv2::find_feature(features, LV2_URID__unmap);
	self->schedule = schedule;
	self->logger = logger;
	self->uris.map(map);
	lv2_atom_forge_init(&self->forge, map);

	lv2::host_options_t o;
	o.read((const LV2_Options_Option*)lv2::find_feature(
			   features, LV2_OPTIONS__options),
		map, self->uris.num);
	if (o.sample_rate > 0 && std::fabs(o.sample_rate - rate) > 0.5)
		lv2_log_warning(&logger,
			"Thump: parameters:sampleRate %g differs from instantiate's %g\n",
			o.sample_rate, rate);
	self->rate = rate;
	self->rate_option = float(rate);
	self->level.reset(float(rate), dsp::db_to_gain(ranges[5].def), 10.f);

	// The first kit is rendered here, where blocking is allowed
	self->kit = render_kit(0, 0.f, 1.f, rate);
	lv2_log_note(&logger, "Thump%s: %g Hz, %s\n", self->mono ? " Mono" : "",
		rate, bundle_path);
	return self;
}

void connect_port(LV2_Handle h, std::uint32_t port, void* data) {
	auto* self = (thump_t*)h;
	switch (port) {
	case p_control: self->control = (const LV2_Atom_Sequence*)data; break;
	case p_notify:	self->notify = (LV2_Atom_Sequence*)data; break;
	case p_step:	self->step = (float*)data; break;
	case p_out_l:	self->out[0] = (float*)data; break;
	case p_out_r:
		if (!self->mono) self->out[1] = (float*)data;
		break;
	default:
		if (port >= p_kit && port < p_step)
			self->params[port - p_kit] = (const float*)data;
	}
}

void activate(LV2_Handle h) {
	auto* self = (thump_t*)h;
	std::fill(std::begin(self->voice_pos), std::end(self->voice_pos), -1);
	self->rolling = false;
	self->current_step = -1;
	self->send_pattern = true;
}

void run(LV2_Handle h, std::uint32_t frames) { ((thump_t*)h)->run(frames); }

void deactivate(LV2_Handle) {}

void cleanup(LV2_Handle h) { delete (thump_t*)h; }

// ---- worker:interface

LV2_Worker_Status work(LV2_Handle h, LV2_Worker_Respond_Function respond,
	LV2_Worker_Respond_Handle handle, std::uint32_t size, const void* data) {
	auto* self = (thump_t*)h;
	if (size != sizeof(work_t)) return LV2_WORKER_ERR_UNKNOWN;
	work_t w;
	std::memcpy(&w, data, sizeof(w));
	if (w.kind == work_t::free_kit) {
		delete w.old;
		return LV2_WORKER_SUCCESS;
	}
	kit_t* k = render_kit(w.kit, w.tune, w.decay, w.rate);
	lv2_log_note(&self->logger,
		"Thump: rendered the %s kit, %+g st, decay %.2f\n", kit_names[w.kit],
		w.tune, w.decay);
	return respond(handle, sizeof(k), &k);
}

LV2_Worker_Status work_response(
	LV2_Handle h, std::uint32_t size, const void* body) {
	if (size != sizeof(kit_t*)) return LV2_WORKER_ERR_UNKNOWN;
	kit_t* k;
	std::memcpy(&k, body, sizeof(k));
	((thump_t*)h)->swap_kit(k);
	return LV2_WORKER_SUCCESS;
}

LV2_Worker_Status end_run(LV2_Handle h) {
	((thump_t*)h)->end_run();
	return LV2_WORKER_SUCCESS;
}

const LV2_Worker_Interface worker_interface = { work, work_response, end_run };

// ---- state:interface

LV2_State_Status save(LV2_Handle h, LV2_State_Store_Function store,
	LV2_State_Handle handle, std::uint32_t flags,
	const LV2_Feature* const* features) {
	auto* self = (thump_t*)h;
	std::uint8_t cells[num_drums * num_steps];
	self->get_pattern(cells);
	const std::uint32_t pod = LV2_STATE_IS_POD | LV2_STATE_IS_PORTABLE;
	LV2_State_Status st = store(handle, self->uris.pattern, cells,
		sizeof(cells), self->uris.atom_chunk, pod);
	if (st != LV2_STATE_SUCCESS) return st;
	const char* n = self->pattern_name();
	return store(handle, self->uris.pattern_name, n, std::strlen(n) + 1,
		self->uris.atom_string, pod);
}

LV2_State_Status restore(LV2_Handle h, LV2_State_Retrieve_Function retrieve,
	LV2_State_Handle handle, std::uint32_t flags,
	const LV2_Feature* const* features) {
	auto* self = (thump_t*)h;
	std::size_t size = 0;
	std::uint32_t type = 0, fl = 0;
	const void* v = retrieve(handle, self->uris.pattern, &size, &type, &fl);
	if (v && type == self->uris.atom_chunk &&
		size == std::size_t(num_drums * num_steps))
		self->set_pattern((const std::uint8_t*)v);
	else if (v) {
		lv2_log_warning(&self->logger,
			"Thump: ignoring a pattern of %zu bytes (type %u)\n", size, type);
		return LV2_STATE_ERR_BAD_TYPE;
	}

	v = retrieve(handle, self->uris.pattern_name, &size, &type, &fl);
	if (v && type == self->uris.atom_string && size > 0) {
		std::snprintf(
			self->name, sizeof(self->name), "%.*s", int(size), (const char*)v);
		self->edited = false;
	}
	self->send_pattern = true;
	lv2_log_note(&self->logger, "Thump: restored \"%s\"\n", self->name);
	return LV2_STATE_SUCCESS;
}

const LV2_State_Interface state_interface = { save, restore };

// ---- options:interface

std::uint32_t options_get(LV2_Handle h, LV2_Options_Option* options) {
	auto* self = (thump_t*)h;
	std::uint32_t status = LV2_OPTIONS_SUCCESS;
	for (LV2_Options_Option* o = options; o->key; ++o) {
		if (o->key != self->uris.param_sample_rate) {
			status |= LV2_OPTIONS_ERR_BAD_KEY;
			continue;
		}
		o->size = sizeof(float);
		o->type = self->uris.num.atom_float;
		o->value = &self->rate_option;
	}
	return status;
}

std::uint32_t options_set(LV2_Handle h, const LV2_Options_Option* options) {
	auto* self = (thump_t*)h;
	std::uint32_t status = LV2_OPTIONS_SUCCESS;
	for (const LV2_Options_Option* o = options; o->key; ++o) {
		double v;
		if (o->key != self->uris.param_sample_rate) {
			status |= LV2_OPTIONS_ERR_BAD_KEY;
		} else if (!self->uris.num.read(o->type, o->size, o->value, &v) ||
				   v <= 0) {
			status |= LV2_OPTIONS_ERR_BAD_VALUE;
		} else if (v != self->rate) {
			// Instantiation class: render here, nothing is running
			kit_t* k = render_kit(
				self->kit->kit, self->kit->tune, self->kit->decay, v);
			delete self->kit;
			self->kit = k;
			self->rate = v;
			self->rate_option = float(v);
			self->level.reset(float(v), self->level.value, 10.f);
			lv2_log_note(&self->logger, "Thump: sample rate now %g Hz\n", v);
		}
	}
	return status;
}

const LV2_Options_Interface options_interface = { options_get, options_set };

const void* extension_data(const char* uri) {
	if (!std::strcmp(uri, LV2_STATE__interface)) return &state_interface;
	if (!std::strcmp(uri, LV2_WORKER__interface)) return &worker_interface;
	if (!std::strcmp(uri, LV2_OPTIONS__interface)) return &options_interface;
	return nullptr;
}

const LV2_Descriptor descriptors[2] = {
	{ THUMP_URI, instantiate, connect_port, activate, run, deactivate, cleanup,
		extension_data },
	{ THUMP_MONO_URI, instantiate, connect_port, activate, run, deactivate,
		cleanup, extension_data },
};

// ---- LV2_Lib_Descriptor

/** The library handle: where the bundle is, for the log. */
struct library_t {
	LV2_Lib_Descriptor desc;
	std::string bundle;
};

const LV2_Descriptor* get_plugin(LV2_Lib_Handle h, std::uint32_t index) {
	return index < 2 ? &descriptors[index] : nullptr;
}

void lib_cleanup(LV2_Lib_Handle h) { delete (library_t*)h; }

} // namespace

} // namespace rvx::thump

LV2_SYMBOL_EXPORT const LV2_Lib_Descriptor* lv2_lib_descriptor(
	const char* bundle_path, const LV2_Feature* const* features) {
	using namespace rvx::thump;
	auto* lib = new (std::nothrow) library_t;
	if (!lib) return nullptr;
	lib->bundle = bundle_path ? bundle_path : "";
	lib->desc = { lib, sizeof(LV2_Lib_Descriptor), lib_cleanup, get_plugin };
	return &lib->desc;
}
