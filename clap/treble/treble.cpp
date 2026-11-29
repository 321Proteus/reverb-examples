/**
 * @file treble.cpp
 * @brief Treble: CLAP 8-voice two-operator FM bell instrument.
 */
#include <clap/clap.h>

#include <cmath>
#include <cstring>

#include "rvx/clap_glue.h"
#include "rvx/dsp.h"
#include "rvx/ui.h"

namespace rvx::treble {

enum param_id_t : clap_id { p_ratio, p_index, p_decay, p_count };

static const clap::param_def_t param_defs[p_count] = {
	{ "Ratio", "%.2f", 0.5, 8.0, 3.5 },
	{ "Index", "%.2f", 0.0, 10.0, 2.0 },
	{ "Decay", "%.2f s", 0.1, 5.0, 1.5 },
};

static const char* const labels[p_count] = { "RATIO", "INDEX", "DECAY" };
static const float default_norm[p_count] = { 0.4f, 0.2f, 0.2857f };

static const char* const features[] = { CLAP_PLUGIN_FEATURE_INSTRUMENT,
	CLAP_PLUGIN_FEATURE_SYNTHESIZER, CLAP_PLUGIN_FEATURE_STEREO, nullptr };

static const clap_plugin_descriptor_t descriptor = {
	CLAP_VERSION_INIT,
	"com.reverb-examples.treble",
	"Treble",
	"REverb Examples",
	"https://github.com/321Proteus/reverb",
	"https://github.com/321Proteus/reverb",
	"https://github.com/321Proteus/reverb",
	"1.0.0",
	"Eight-voice two-operator FM bell synthesizer",
	features,
};

constexpr int num_voices = 8;

/** One FM voice: sine carrier phase-modulated by a sine modulator. */
struct voice_t {
	bool active = false;
	bool released = false;
	std::int32_t note_id = -1;
	std::int16_t port = 0, channel = 0, key = 0;
	std::uint64_t age = 0;
	float freq = 0.f, vel = 0.f, pan = 0.5f;
	float cphase = 0.f, mphase = 0.f, env = 0.f;
};

/** One Treble instance. */
struct plugin_t {
	clap_plugin_t plugin;
	const clap_host_t* host;
	clap::params_t<p_count> params;
	clap::edit_listener_t<p_count> listener;
	clap::gui_ctl_t gui;

	double sample_rate = 44100.0;
	std::uint64_t counter = 0;
	voice_t voices[num_voices];
	dsp::smoother_t ratio, index;

	explicit plugin_t(const clap_host_t* h)
		: host(h), params(param_defs), listener(params, h) {}

	/** Silences every voice and rewinds the smoothers. */
	void reset_dsp() {
		for (voice_t& v : voices)
			v = voice_t();
		ratio.reset((float)sample_rate, params.get(p_ratio), 20.f);
		index.reset((float)sample_rate, params.get(p_index), 20.f);
	}

	/** Smoothed value step that snaps to the target to avoid denormals. */
	static float step(dsp::smoother_t& s) {
		float v = s.next();
		if (std::fabs(v - s.target) < 1e-7f) v = s.value = s.target;
		return v;
	}

	/** Tells the host a voice has ended. */
	void note_end(
		const clap_output_events_t* out, const voice_t& v, std::uint32_t time) {
		if (!out) return;
		clap_event_note_t ev = {};
		ev.header.size = sizeof(ev);
		ev.header.time = time;
		ev.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
		ev.header.type = CLAP_EVENT_NOTE_END;
		ev.header.flags = 0;
		ev.note_id = v.note_id;
		ev.port_index = v.port;
		ev.channel = v.channel;
		ev.key = v.key;
		ev.velocity = 0.0;
		out->try_push(out, &ev.header);
	}

	/** Starts a note, stealing the oldest voice when all are busy. */
	void note_on(const clap_output_events_t* out, std::uint32_t time,
		std::int32_t id, int port, int channel, int key, float vel) {
		voice_t* slot = nullptr;
		for (voice_t& v : voices)
			if (!v.active) {
				slot = &v;
				break;
			}
		if (!slot) {
			slot = &voices[0];
			for (voice_t& v : voices)
				if (v.age < slot->age) slot = &v;
			note_end(out, *slot, time);
		}
		*slot = voice_t();
		slot->active = true;
		slot->note_id = id;
		slot->port = (std::int16_t)port;
		slot->channel = (std::int16_t)channel;
		slot->key = (std::int16_t)key;
		slot->freq = dsp::note_to_hz((float)key);
		slot->vel = vel;
		slot->env = 1.f;
		slot->age = ++counter;
		slot->pan = 0.3f + 0.4f * (float)((key * 7) % 12) / 11.f;
	}

	/** True when `v` matches a CLAP note event (-1 is a wildcard). */
	static bool matches(const voice_t& v, const clap_event_note_t* e) {
		return v.active && (e->note_id < 0 || e->note_id == v.note_id) &&
			   (e->port_index < 0 || e->port_index == v.port) &&
			   (e->channel < 0 || e->channel == v.channel) &&
			   (e->key < 0 || e->key == v.key);
	}

	/** Dispatches one input event at its sample time. */
	void handle(const clap_event_header_t* h, const clap_output_events_t* out) {
		params.handle(h);
		if (h->space_id != CLAP_CORE_EVENT_SPACE_ID) return;
		switch (h->type) {
		case CLAP_EVENT_NOTE_ON: {
			const auto* e = reinterpret_cast<const clap_event_note_t*>(h);
			note_on(out, h->time, e->note_id, e->port_index, e->channel, e->key,
				(float)e->velocity);
			break;
		}
		case CLAP_EVENT_NOTE_OFF: {
			const auto* e = reinterpret_cast<const clap_event_note_t*>(h);
			for (voice_t& v : voices)
				if (matches(v, e)) v.released = true;
			break;
		}
		case CLAP_EVENT_NOTE_CHOKE: {
			const auto* e = reinterpret_cast<const clap_event_note_t*>(h);
			for (voice_t& v : voices)
				if (matches(v, e)) {
					note_end(out, v, h->time);
					v.active = false;
				}
			break;
		}
		case CLAP_EVENT_MIDI: {
			const auto* e = reinterpret_cast<const clap_event_midi_t*>(h);
			const int status = e->data[0] & 0xF0, ch = e->data[0] & 0x0F,
					  key = e->data[1] & 0x7F;
			if (status == 0x90 && e->data[2] > 0) {
				note_on(out, h->time, -1, e->port_index, ch, key,
					(float)e->data[2] / 127.f);
			} else if (status == 0x80 || status == 0x90) {
				for (voice_t& v : voices)
					if (v.active && v.key == key && v.channel == ch &&
						v.port == (std::int16_t)e->port_index)
						v.released = true;
			} else if (status == 0xB0 && key == 123) {
				for (voice_t& v : voices)
					v.released = true;
			}
			break;
		}
		default: break;
		}
	}

	/** Mixes frames [from, to) into the output; ends finished voices. */
	void render(const clap_process_t* p, std::uint32_t from, std::uint32_t to) {
		float* l = p->audio_outputs[0].data32[0];
		float* r = p->audio_outputs[0].channel_count > 1
					   ? p->audio_outputs[0].data32[1]
					   : l;
		ratio.target = params.get(p_ratio);
		index.target = params.get(p_index);
		const float sr = (float)sample_rate;
		const float decay_coeff = std::exp(-6.9f / (params.get(p_decay) * sr));
		const float release_coeff = std::exp(-6.9f / (0.08f * sr));
		for (std::uint32_t i = from; i < to; ++i) {
			const float rt = step(ratio), ix = step(index);
			float sl = 0.f, sr_out = 0.f;
			for (voice_t& v : voices) {
				if (!v.active) continue;
				float mod = std::sin(2.f * dsp::pi * v.mphase) * ix * v.env;
				float s = std::sin(2.f * dsp::pi * v.cphase + mod) * v.env *
						  v.vel * 0.25f;
				v.cphase += v.freq / sr;
				v.cphase -= std::floor(v.cphase);
				v.mphase += v.freq * rt / sr;
				v.mphase -= std::floor(v.mphase);
				v.env *= v.released ? release_coeff : decay_coeff;
				sl += s * (1.f - v.pan);
				sr_out += s * v.pan;
				if (v.env < 1e-4f) {
					v.active = false;
					note_end(p->out_events, v, i);
				}
			}
			l[i] += sl * 2.f;
			if (r != l) r[i] += sr_out * 2.f;
		}
	}
};

static plugin_t* self(const clap_plugin_t* p) {
	return static_cast<plugin_t*>(p->plugin_data);
}

/** @brief clap_plugin_t::init. */
static bool plugin_init(const clap_plugin_t* p) { return true; }

/** @brief clap_plugin_t::destroy. */
static void plugin_destroy(const clap_plugin_t* p) {
	plugin_t* t = self(p);
	t->gui.destroy();
	delete t;
}

/** @brief clap_plugin_t::activate. */
static bool plugin_activate(const clap_plugin_t* p, double sample_rate,
	std::uint32_t min_frames, std::uint32_t max_frames) {
	plugin_t* t = self(p);
	t->sample_rate = sample_rate;
	t->reset_dsp();
	return true;
}

/** @brief clap_plugin_t::deactivate. */
static void plugin_deactivate(const clap_plugin_t* p) {}

/** @brief clap_plugin_t::start_processing. */
static bool plugin_start_processing(const clap_plugin_t* p) { return true; }

/** @brief clap_plugin_t::stop_processing. */
static void plugin_stop_processing(const clap_plugin_t* p) {}

/** @brief clap_plugin_t::reset. */
static void plugin_reset(const clap_plugin_t* p) { self(p)->reset_dsp(); }

/** @brief clap_plugin_t::process: splits the block at events. */
static clap_process_status plugin_process(
	const clap_plugin_t* p, const clap_process_t* proc) {
	plugin_t* t = self(p);
	if (proc->audio_outputs_count < 1) return CLAP_PROCESS_ERROR;
	const std::uint32_t frames = proc->frames_count;
	for (std::uint32_t c = 0; c < proc->audio_outputs[0].channel_count; ++c)
		std::memset(
			proc->audio_outputs[0].data32[c], 0, frames * sizeof(float));
	t->params.drain(proc->out_events);
	const std::uint32_t n =
		proc->in_events ? proc->in_events->size(proc->in_events) : 0;
	std::uint32_t pos = 0;
	for (std::uint32_t k = 0; k < n; ++k) {
		const clap_event_header_t* h = proc->in_events->get(proc->in_events, k);
		std::uint32_t at = h->time < frames ? h->time : frames;
		if (at > pos) {
			t->render(proc, pos, at);
			pos = at;
		}
		t->handle(h, proc->out_events);
	}
	if (pos < frames) t->render(proc, pos, frames);
	return CLAP_PROCESS_CONTINUE;
}

/** @brief clap_plugin_t::on_main_thread. */
static void plugin_on_main_thread(const clap_plugin_t* p) {}

/** @brief audio-ports.count: one stereo output, no inputs. */
static std::uint32_t ports_count(const clap_plugin_t* p, bool is_input) {
	return is_input ? 0 : 1;
}

/** @brief audio-ports.get. */
static bool ports_get(const clap_plugin_t* p, std::uint32_t index,
	bool is_input, clap_audio_port_info_t* info) {
	if (is_input || index != 0) return false;
	info->id = 0;
	clap::copy_str(info->name, sizeof(info->name), "Main");
	info->flags = CLAP_AUDIO_PORT_IS_MAIN;
	info->channel_count = 2;
	info->port_type = CLAP_PORT_STEREO;
	info->in_place_pair = CLAP_INVALID_ID;
	return true;
}

static const clap_plugin_audio_ports_t audio_ports_ext = { ports_count,
	ports_get };

/** @brief params.count. */
static std::uint32_t params_count(const clap_plugin_t* p) { return p_count; }

/** @brief params.get_info. */
static bool params_get_info(
	const clap_plugin_t* p, std::uint32_t index, clap_param_info_t* info) {
	return self(p)->params.info(index, info);
}

/** @brief params.get_value. */
static bool params_get_value(
	const clap_plugin_t* p, clap_id id, double* value) {
	return self(p)->params.get_value(id, value);
}

/** @brief params.value_to_text. */
static bool params_value_to_text(const clap_plugin_t* p, clap_id id,
	double value, char* out, std::uint32_t size) {
	return self(p)->params.value_to_text(id, value, out, size);
}

/** @brief params.text_to_value. */
static bool params_text_to_value(
	const clap_plugin_t* p, clap_id id, const char* text, double* out) {
	return self(p)->params.text_to_value(id, text, out);
}

/** @brief params.flush (not processing). */
static void params_flush(const clap_plugin_t* p, const clap_input_events_t* in,
	const clap_output_events_t* out) {
	self(p)->params.flush(in, out);
}

static const clap_plugin_params_t params_ext = { params_count, params_get_info,
	params_get_value, params_value_to_text, params_text_to_value,
	params_flush };

/** @brief state.save. */
static bool state_save(const clap_plugin_t* p, const clap_ostream_t* stream) {
	return self(p)->params.save(stream);
}

/** @brief state.load. */
static bool state_load(const clap_plugin_t* p, const clap_istream_t* stream) {
	return self(p)->params.load(stream);
}

static const clap_plugin_state_t state_ext = { state_save, state_load };

/** @brief note-ports.count: one note input. */
static std::uint32_t note_ports_count(const clap_plugin_t* p, bool is_input) {
	return is_input ? 1 : 0;
}

/** @brief note-ports.get. */
static bool note_ports_get(const clap_plugin_t* p, std::uint32_t index,
	bool is_input, clap_note_port_info_t* info) {
	if (!is_input || index != 0) return false;
	info->id = 0;
	info->supported_dialects = CLAP_NOTE_DIALECT_CLAP | CLAP_NOTE_DIALECT_MIDI;
	info->preferred_dialect = CLAP_NOTE_DIALECT_CLAP;
	clap::copy_str(info->name, sizeof(info->name), "Notes");
	return true;
}

static const clap_plugin_note_ports_t note_ports_ext = { note_ports_count,
	note_ports_get };

/** @brief gui.is_api_supported. */
static bool gui_is_api_supported(
	const clap_plugin_t* p, const char* api, bool is_floating) {
	return clap::gui_api_supported(api, is_floating);
}

/** @brief gui.get_preferred_api. */
static bool gui_get_preferred_api(
	const clap_plugin_t* p, const char** api, bool* is_floating) {
	*api = clap::native_api();
	*is_floating = false;
	return true;
}

/** @brief gui.create. */
static bool gui_create(
	const clap_plugin_t* p, const char* api, bool is_floating) {
	plugin_t* t = self(p);
	if (!clap::gui_api_supported(api, is_floating)) return false;
	static const ui::editor_desc_t desc = { "TREBLE", "CLAP INSTRUMENT",
		ui::theme_magenta, p_count, labels, default_norm };
	t->gui.destroy();
	if (!t->gui.create(desc, t->listener, t->host)) return false;
	for (std::size_t i = 0; i < p_count; ++i)
		t->params.host_dirty[i].store(true);
	return true;
}

/** @brief gui.destroy. */
static void gui_destroy(const clap_plugin_t* p) { self(p)->gui.destroy(); }

/** @brief gui.set_scale: handled by the OS view, not needed. */
static bool gui_set_scale(const clap_plugin_t* p, double scale) {
	return false;
}

/** @brief gui.get_size. */
static bool gui_get_size(
	const clap_plugin_t* p, std::uint32_t* width, std::uint32_t* height) {
	*width = ui::editor_t::width;
	*height = ui::editor_t::height;
	return true;
}

/** @brief gui.can_resize. */
static bool gui_can_resize(const clap_plugin_t* p) { return false; }

/** @brief gui.get_resize_hints. */
static bool gui_get_resize_hints(
	const clap_plugin_t* p, clap_gui_resize_hints_t* hints) {
	return false;
}

/** @brief gui.adjust_size. */
static bool gui_adjust_size(
	const clap_plugin_t* p, std::uint32_t* width, std::uint32_t* height) {
	*width = ui::editor_t::width;
	*height = ui::editor_t::height;
	return true;
}

/** @brief gui.set_size. */
static bool gui_set_size(
	const clap_plugin_t* p, std::uint32_t width, std::uint32_t height) {
	return false;
}

/** @brief gui.set_parent. */
static bool gui_set_parent(
	const clap_plugin_t* p, const clap_window_t* window) {
	return self(p)->gui.set_parent(window);
}

/** @brief gui.set_transient: floating windows are unsupported. */
static bool gui_set_transient(
	const clap_plugin_t* p, const clap_window_t* window) {
	return false;
}

/** @brief gui.suggest_title. */
static void gui_suggest_title(const clap_plugin_t* p, const char* title) {}

/** @brief gui.show. */
static bool gui_show(const clap_plugin_t* p) {
	return self(p)->gui.editor != nullptr;
}

/** @brief gui.hide. */
static bool gui_hide(const clap_plugin_t* p) { return true; }

static const clap_plugin_gui_t gui_ext = { gui_is_api_supported,
	gui_get_preferred_api, gui_create, gui_destroy, gui_set_scale, gui_get_size,
	gui_can_resize, gui_get_resize_hints, gui_adjust_size, gui_set_size,
	gui_set_parent, gui_set_transient, gui_suggest_title, gui_show, gui_hide };

/** @brief timer-support.on_timer: refreshes and repaints the editor. */
static void timer_on_timer(const clap_plugin_t* p, clap_id timer_id) {
	self(p)->gui.tick(self(p)->params);
}

static const clap_plugin_timer_support_t timer_ext = { timer_on_timer };

#if defined(__linux__)
/** @brief posix-fd-support.on_fd: pumps X11 events. */
static void fd_on_fd(
	const clap_plugin_t* p, int fd, clap_posix_fd_flags_t flags) {
	self(p)->gui.tick(self(p)->params);
}

static const clap_plugin_posix_fd_support_t fd_ext = { fd_on_fd };
#endif

/** @brief clap_plugin_t::get_extension. */
static const void* plugin_get_extension(
	const clap_plugin_t* p, const char* id) {
	if (!std::strcmp(id, CLAP_EXT_AUDIO_PORTS)) return &audio_ports_ext;
	if (!std::strcmp(id, CLAP_EXT_PARAMS)) return &params_ext;
	if (!std::strcmp(id, CLAP_EXT_STATE)) return &state_ext;
	if (!std::strcmp(id, CLAP_EXT_NOTE_PORTS)) return &note_ports_ext;
	if (!std::strcmp(id, CLAP_EXT_GUI)) return &gui_ext;
	if (!std::strcmp(id, CLAP_EXT_TIMER_SUPPORT)) return &timer_ext;
#if defined(__linux__)
	if (!std::strcmp(id, CLAP_EXT_POSIX_FD_SUPPORT)) return &fd_ext;
#endif
	return nullptr;
}

/** @brief factory.get_plugin_count. */
static std::uint32_t factory_get_plugin_count(const clap_plugin_factory_t* f) {
	return 1;
}

/** @brief factory.get_plugin_descriptor. */
static const clap_plugin_descriptor_t* factory_get_plugin_descriptor(
	const clap_plugin_factory_t* f, std::uint32_t index) {
	return index == 0 ? &descriptor : nullptr;
}

/** @brief factory.create_plugin. */
static const clap_plugin_t* factory_create_plugin(
	const clap_plugin_factory_t* f, const clap_host_t* host,
	const char* plugin_id) {
	if (!host || !plugin_id || std::strcmp(plugin_id, descriptor.id) != 0)
		return nullptr;
	if (!clap_version_is_compatible(host->clap_version)) return nullptr;
	plugin_t* t = new plugin_t(host);
	t->plugin.desc = &descriptor;
	t->plugin.plugin_data = t;
	t->plugin.init = plugin_init;
	t->plugin.destroy = plugin_destroy;
	t->plugin.activate = plugin_activate;
	t->plugin.deactivate = plugin_deactivate;
	t->plugin.start_processing = plugin_start_processing;
	t->plugin.stop_processing = plugin_stop_processing;
	t->plugin.reset = plugin_reset;
	t->plugin.process = plugin_process;
	t->plugin.get_extension = plugin_get_extension;
	t->plugin.on_main_thread = plugin_on_main_thread;
	return &t->plugin;
}

static const clap_plugin_factory_t plugin_factory = { factory_get_plugin_count,
	factory_get_plugin_descriptor, factory_create_plugin };

/** @brief clap_entry.init. */
static bool entry_init(const char* plugin_path) { return true; }

/** @brief clap_entry.deinit. */
static void entry_deinit() {}

/** @brief clap_entry.get_factory. */
static const void* entry_get_factory(const char* factory_id) {
	if (std::strcmp(factory_id, CLAP_PLUGIN_FACTORY_ID) == 0)
		return &plugin_factory;
	return nullptr;
}

} // namespace rvx::treble

extern "C" CLAP_EXPORT const clap_plugin_entry_t clap_entry = {
	CLAP_VERSION_INIT, rvx::treble::entry_init, rvx::treble::entry_deinit,
	rvx::treble::entry_get_factory
};
