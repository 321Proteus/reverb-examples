/**
 * @file clap_glue.h
 * @brief Plain C++17 glue shared by the CLAP examples: parameter table and
 * GUI->host event queue, state blob helpers and the editor/timer/fd wiring.
 *
 * Only small, header-only helpers live here. Each plugin keeps its own
 * clap_plugin_t callbacks, extension tables and factory so the binaries stay
 * easy to analyse.
 */
#pragma once

#include <clap/clap.h>

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>

#include "rvx/ui.h"

namespace rvx::clap {

/** The window API this build embeds into. */
inline const char* native_api() {
#if defined(_WIN32)
	return CLAP_WINDOW_API_WIN32;
#elif defined(__APPLE__)
	return CLAP_WINDOW_API_COCOA;
#else
	return CLAP_WINDOW_API_X11;
#endif
}

/** Copies `src` into a fixed char array, always terminating. */
inline void copy_str(char* dst, std::size_t size, const char* src) {
	std::snprintf(dst, size, "%s", src);
}

/** Static description of one parameter (plain, unnormalised units). */
struct param_def_t {
	const char* name;
	const char* fmt; ///< printf format for one double, e.g. "%.2f Hz"
	double min, max, def;
};

/** Writes the whole buffer, tolerating partial writes. */
inline bool write_all(
	const clap_ostream_t* s, const void* data, std::size_t size) {
	const char* p = static_cast<const char*>(data);
	while (size) {
		std::int64_t n = s->write(s, p, size);
		if (n <= 0) return false;
		p += n;
		size -= static_cast<std::size_t>(n);
	}
	return true;
}

/** Reads exactly `size` bytes, tolerating partial reads. */
inline bool read_all(const clap_istream_t* s, void* data, std::size_t size) {
	char* p = static_cast<char*>(data);
	while (size) {
		std::int64_t n = s->read(s, p, size);
		if (n <= 0) return false;
		p += n;
		size -= static_cast<std::size_t>(n);
	}
	return true;
}

/**
 * Parameter values shared between host, audio and GUI threads.
 *
 * Values are atomics; GUI edits are recorded as per-parameter flags that the
 * audio thread (process/flush) turns into gesture and value events.
 */
template <std::size_t N> struct params_t {
	static constexpr std::uint32_t flag_begin = 1, flag_value = 2, flag_end = 4;
	static constexpr std::uint32_t state_magic = 0x31585652u; // "RVX1"
	static constexpr std::uint32_t state_version = 1;

	const param_def_t* defs;
	std::atomic<float> value[N];
	std::atomic<std::uint32_t> gui_flags[N];
	std::atomic<bool> host_dirty[N];

	explicit params_t(const param_def_t* d) : defs(d) {
		for (std::size_t i = 0; i < N; ++i) {
			value[i].store(static_cast<float>(d[i].def));
			gui_flags[i].store(0);
			host_dirty[i].store(false);
		}
	}

	float get(std::size_t i) const {
		return value[i].load(std::memory_order_relaxed);
	}

	float clamp(std::size_t i, double v) const {
		if (!(v == v)) v = defs[i].def;
		return static_cast<float>(v < defs[i].min
									  ? defs[i].min
									  : (v > defs[i].max ? defs[i].max : v));
	}
	float to_norm(std::size_t i, double v) const {
		return static_cast<float>(
			(v - defs[i].min) / (defs[i].max - defs[i].min));
	}
	double from_norm(std::size_t i, double n) const {
		n = n < 0 ? 0 : (n > 1 ? 1 : n);
		return defs[i].min + n * (defs[i].max - defs[i].min);
	}

	/** Host-originated change; flags the GUI to refresh. */
	void set_from_host(std::size_t i, double v) {
		value[i].store(clamp(i, v), std::memory_order_relaxed);
		host_dirty[i].store(true, std::memory_order_release);
	}

	void gui_begin(std::size_t i) { gui_flags[i].fetch_or(flag_begin); }
	void gui_set(std::size_t i, float norm) {
		value[i].store(clamp(i, from_norm(i, norm)), std::memory_order_relaxed);
		gui_flags[i].fetch_or(flag_value);
	}
	void gui_end(std::size_t i) { gui_flags[i].fetch_or(flag_end); }

	/** Pushes a gesture begin/end event for parameter `i`. */
	static void push_gesture(
		const clap_output_events_t* out, std::size_t i, std::uint16_t type) {
		clap_event_param_gesture_t ev = {};
		ev.header.size = sizeof(ev);
		ev.header.time = 0;
		ev.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
		ev.header.type = type;
		ev.header.flags = CLAP_EVENT_IS_LIVE;
		ev.param_id = static_cast<clap_id>(i);
		out->try_push(out, &ev.header);
	}

	/** Audio thread: forwards pending GUI edits to the host. */
	void drain(const clap_output_events_t* out) {
		if (!out) return;
		for (std::size_t i = 0; i < N; ++i) {
			std::uint32_t f = gui_flags[i].exchange(0);
			if (!f) continue;
			if (f & flag_begin)
				push_gesture(out, i, CLAP_EVENT_PARAM_GESTURE_BEGIN);
			if (f & flag_value) {
				clap_event_param_value_t ev = {};
				ev.header.size = sizeof(ev);
				ev.header.time = 0;
				ev.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
				ev.header.type = CLAP_EVENT_PARAM_VALUE;
				ev.header.flags = CLAP_EVENT_IS_LIVE;
				ev.param_id = static_cast<clap_id>(i);
				ev.cookie = nullptr;
				ev.note_id = -1;
				ev.port_index = -1;
				ev.channel = -1;
				ev.key = -1;
				ev.value = get(i);
				out->try_push(out, &ev.header);
			}
			if (f & flag_end)
				push_gesture(out, i, CLAP_EVENT_PARAM_GESTURE_END);
		}
	}

	/** Applies a host parameter event; other events are ignored. */
	void handle(const clap_event_header_t* h) {
		if (h->space_id != CLAP_CORE_EVENT_SPACE_ID ||
			h->type != CLAP_EVENT_PARAM_VALUE)
			return;
		const auto* ev = reinterpret_cast<const clap_event_param_value_t*>(h);
		if (ev->param_id < N) set_from_host(ev->param_id, ev->value);
	}

	/** params.flush body: host events in, GUI edits out. */
	void flush(const clap_input_events_t* in, const clap_output_events_t* out) {
		if (in)
			for (std::uint32_t k = 0, n = in->size(in); k < n; ++k)
				handle(in->get(in, k));
		drain(out);
	}

	void format(std::size_t i, double v, char* out, std::size_t size) const {
		std::snprintf(out, size, defs[i].fmt, v);
	}

	bool info(std::uint32_t i, clap_param_info_t* p) const {
		if (i >= N) return false;
		std::memset(p, 0, sizeof(*p));
		p->id = i;
		p->flags = CLAP_PARAM_IS_AUTOMATABLE;
		p->cookie = nullptr;
		copy_str(p->name, sizeof(p->name), defs[i].name);
		p->module[0] = 0;
		p->min_value = defs[i].min;
		p->max_value = defs[i].max;
		p->default_value = defs[i].def;
		return true;
	}

	bool get_value(clap_id id, double* out) const {
		if (id >= N) return false;
		*out = get(id);
		return true;
	}

	bool value_to_text(
		clap_id id, double v, char* out, std::uint32_t size) const {
		if (id >= N) return false;
		format(id, v, out, size);
		return true;
	}

	bool text_to_value(clap_id id, const char* text, double* out) const {
		if (id >= N) return false;
		char* end = nullptr;
		double v = std::strtod(text, &end);
		if (end == text) return false;
		*out = clamp(id, v);
		return true;
	}

	/** Versioned blob: magic, version, count, then float values. */
	bool save(const clap_ostream_t* s) const {
		std::uint32_t hdr[3] = { state_magic, state_version,
			static_cast<std::uint32_t>(N) };
		float v[N];
		for (std::size_t i = 0; i < N; ++i)
			v[i] = get(i);
		return write_all(s, hdr, sizeof(hdr)) && write_all(s, v, sizeof(v));
	}

	bool load(const clap_istream_t* s) {
		std::uint32_t hdr[3];
		if (!read_all(s, hdr, sizeof(hdr))) return false;
		if (hdr[0] != state_magic || hdr[1] != state_version || hdr[2] > 64)
			return false;
		float v[64];
		if (!read_all(s, v, hdr[2] * sizeof(float))) return false;
		for (std::size_t i = 0; i < N && i < hdr[2]; ++i)
			set_from_host(i, v[i]);
		return true;
	}
};

/** Editor listener that records edits in a params_t and asks the host to flush.
 */
template <std::size_t N> struct edit_listener_t : ui::listener_t {
	params_t<N>& params;
	const clap_host_t* host;

	edit_listener_t(params_t<N>& p, const clap_host_t* h)
		: params(p), host(h) {}

	void request_flush() {
		auto* hp = static_cast<const clap_host_params_t*>(
			host->get_extension(host, CLAP_EXT_PARAMS));
		if (hp && hp->request_flush) hp->request_flush(host);
	}
	void begin_edit(int i) override {
		params.gui_begin(i);
		request_flush();
	}
	void perform_edit(int i, float norm) override {
		params.gui_set(i, norm);
		request_flush();
	}
	void end_edit(int i) override {
		params.gui_end(i);
		request_flush();
	}
	void format_value(int i, float norm, char* out, std::size_t size) override {
		params.format(i, params.from_norm(i, norm), out, size);
	}
};

/** Owns the editor and its timer / fd registrations with the host. */
struct gui_ctl_t {
	std::unique_ptr<ui::editor_t> editor;
	const clap_host_t* host = nullptr;
	clap_id timer_id = CLAP_INVALID_ID;
	int fd = -1;

	bool create(const ui::editor_desc_t& desc, ui::listener_t& listener,
		const clap_host_t* h) {
		host = h;
		editor.reset(new ui::editor_t(desc, listener));
		auto* t = static_cast<const clap_host_timer_support_t*>(
			host->get_extension(host, CLAP_EXT_TIMER_SUPPORT));
		if (t && t->register_timer) t->register_timer(host, 30, &timer_id);
		register_fd();
		return true;
	}

	/** Linux only: lets the host poll the X11 connection. Idempotent. */
	void register_fd() {
#if defined(__linux__)
		if (!editor || fd >= 0 || editor->fd() < 0) return;
		auto* p = static_cast<const clap_host_posix_fd_support_t*>(
			host->get_extension(host, CLAP_EXT_POSIX_FD_SUPPORT));
		if (p && p->register_fd &&
			p->register_fd(host, editor->fd(), CLAP_POSIX_FD_READ))
			fd = editor->fd();
#endif
	}

	void destroy() {
		if (!editor) return;
		if (timer_id != CLAP_INVALID_ID) {
			auto* t = static_cast<const clap_host_timer_support_t*>(
				host->get_extension(host, CLAP_EXT_TIMER_SUPPORT));
			if (t && t->unregister_timer) t->unregister_timer(host, timer_id);
			timer_id = CLAP_INVALID_ID;
		}
#if defined(__linux__)
		if (fd >= 0) {
			auto* p = static_cast<const clap_host_posix_fd_support_t*>(
				host->get_extension(host, CLAP_EXT_POSIX_FD_SUPPORT));
			if (p && p->unregister_fd) p->unregister_fd(host, fd);
			fd = -1;
		}
#endif
		editor.reset();
	}

	/** Attaches to the host's parent window. */
	bool set_parent(const clap_window_t* w) {
		if (!editor || !w || std::strcmp(w->api, native_api()) != 0)
			return false;
		void* parent = nullptr;
#if defined(_WIN32)
		parent = w->win32;
#elif defined(__APPLE__)
		parent = w->cocoa;
#else
		parent = reinterpret_cast<void*>(static_cast<std::uintptr_t>(w->x11));
#endif
		bool ok = editor->attach(parent);
		register_fd();
		return ok;
	}

	/** Pushes host-side parameter changes to the editor and ticks it. */
	template <std::size_t N> void tick(params_t<N>& p) {
		if (!editor) return;
		for (std::size_t i = 0; i < N; ++i)
			if (p.host_dirty[i].exchange(false, std::memory_order_acquire))
				editor->set_param(static_cast<int>(i), p.to_norm(i, p.get(i)));
		editor->idle();
	}
};

/** gui.is_api_supported body. */
inline bool gui_api_supported(const char* api, bool floating) {
	return !floating && std::strcmp(api, native_api()) == 0;
}

} // namespace rvx::clap
