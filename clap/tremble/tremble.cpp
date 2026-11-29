/**
 * @file tremble.cpp
 * @brief Tremble: CLAP stereo tremolo effect (LFO with sine to square morph).
 */
#include <clap/clap.h>

#include <cmath>
#include <cstring>

#include "rvx/clap_glue.h"
#include "rvx/dsp.h"
#include "rvx/ui.h"

namespace rvx::tremble {

enum param_id_t : clap_id { p_rate, p_depth, p_shape, p_count };

static const clap::param_def_t param_defs[p_count] = {
	{ "Rate", "%.2f Hz", 0.1, 20.0, 4.0 },
	{ "Depth", "%.0f %%", 0.0, 100.0, 60.0 },
	{ "Shape", "%.0f %%", 0.0, 100.0, 0.0 },
};

static const char* const labels[p_count] = { "RATE", "DEPTH", "SHAPE" };
static const float default_norm[p_count] = { 0.1f, 0.6f, 0.f };

static const char* const features[] = { CLAP_PLUGIN_FEATURE_AUDIO_EFFECT,
	CLAP_PLUGIN_FEATURE_TREMOLO, CLAP_PLUGIN_FEATURE_STEREO, nullptr };

static const clap_plugin_descriptor_t descriptor = {
	CLAP_VERSION_INIT,
	"com.reverb-examples.tremble",
	"Tremble",
	"REverb Examples",
	"https://github.com/321Proteus/reverb",
	"https://github.com/321Proteus/reverb",
	"https://github.com/321Proteus/reverb",
	"1.0.0",
	"Stereo tremolo with a sine to square LFO",
	features,
};

/** One tremolo instance. */
struct plugin_t {
	clap_plugin_t plugin;
	const clap_host_t* host;
	clap::params_t<p_count> params;
	clap::edit_listener_t<p_count> listener;
	clap::gui_ctl_t gui;

	double sample_rate = 44100.0;
	float phase = 0.f;
	dsp::smoother_t rate, depth, shape;

	explicit plugin_t(const clap_host_t* h);

	/** Rewinds the DSP state to the current parameter values. */
	void reset_dsp() {
		phase = 0.f;
		rate.reset((float)sample_rate, params.get(p_rate), 20.f);
		depth.reset((float)sample_rate, params.get(p_depth) * 0.01f, 10.f);
		shape.reset((float)sample_rate, params.get(p_shape) * 0.01f, 10.f);
	}

	/** One smoothed value step that snaps to the target to avoid denormals. */
	static float step(dsp::smoother_t& s) {
		float v = s.next();
		if (std::fabs(v - s.target) < 1e-7f) v = s.value = s.target;
		return v;
	}

	/** Renders frames [from, to) in place. */
	void render(const clap_process_t* p, std::uint32_t from, std::uint32_t to) {
		rate.target = params.get(p_rate);
		depth.target = params.get(p_depth) * 0.01f;
		shape.target = params.get(p_shape) * 0.01f;
		const std::uint32_t chans =
			p->audio_inputs[0].channel_count < p->audio_outputs[0].channel_count
				? p->audio_inputs[0].channel_count
				: p->audio_outputs[0].channel_count;
		const float inv_sr = 1.f / (float)sample_rate;
		const float square_norm = 1.f / std::tanh(8.f);
		for (std::uint32_t i = from; i < to; ++i) {
			float r = step(rate), d = step(depth), s = step(shape);
			float sine = std::sin(2.f * dsp::pi * phase);
			float square = std::tanh(8.f * sine) * square_norm;
			float wave = sine + s * (square - sine);
			float gain = 1.f - d * (0.5f - 0.5f * wave);
			phase += r * inv_sr;
			if (phase >= 1.f) phase -= 1.f;
			for (std::uint32_t c = 0; c < chans; ++c)
				p->audio_outputs[0].data32[c][i] =
					p->audio_inputs[0].data32[c][i] * gain;
		}
	}
};

plugin_t::plugin_t(const clap_host_t* h)
	: host(h), params(param_defs), listener(params, h) {}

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

/** @brief clap_plugin_t::process: splits the block at parameter events. */
static clap_process_status plugin_process(
	const clap_plugin_t* p, const clap_process_t* proc) {
	plugin_t* t = self(p);
	if (proc->audio_inputs_count < 1 || proc->audio_outputs_count < 1)
		return CLAP_PROCESS_ERROR;
	t->params.drain(proc->out_events);
	const std::uint32_t frames = proc->frames_count;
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
		t->params.handle(h);
	}
	if (pos < frames) t->render(proc, pos, frames);
	return CLAP_PROCESS_CONTINUE;
}

/** @brief clap_plugin_t::on_main_thread. */
static void plugin_on_main_thread(const clap_plugin_t* p) {}

/** @brief audio-ports.count: one stereo port each way. */
static std::uint32_t ports_count(const clap_plugin_t* p, bool is_input) {
	return 1;
}

/** @brief audio-ports.get. */
static bool ports_get(const clap_plugin_t* p, std::uint32_t index,
	bool is_input, clap_audio_port_info_t* info) {
	if (index != 0) return false;
	info->id = is_input ? 0 : 1;
	clap::copy_str(info->name, sizeof(info->name), "Main");
	info->flags = CLAP_AUDIO_PORT_IS_MAIN;
	info->channel_count = 2;
	info->port_type = CLAP_PORT_STEREO;
	info->in_place_pair = is_input ? 1 : 0;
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

/** @brief latency.get: the effect is zero latency. */
static std::uint32_t latency_get(const clap_plugin_t* p) { return 0; }

static const clap_plugin_latency_t latency_ext = { latency_get };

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
	static const ui::editor_desc_t desc = { "TREMBLE", "CLAP EFFECT",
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
	if (!std::strcmp(id, CLAP_EXT_LATENCY)) return &latency_ext;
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

} // namespace rvx::tremble

extern "C" CLAP_EXPORT const clap_plugin_entry_t clap_entry = {
	CLAP_VERSION_INIT, rvx::tremble::entry_init, rvx::tremble::entry_deinit,
	rvx::tremble::entry_get_factory
};
