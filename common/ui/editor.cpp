/**
 * @file editor.cpp
 * @brief editor_t: parameter state and mouse interaction driven by the
 * skin's controls; painting is done by the skin and the window by the
 * platform backend (view.h).
 */
#include "rvx/ui.h"

#include "rvx/canvas.h"
#include "rvx/widgets.h"
#include "view.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace rvx::ui {

namespace {
float clamp01(float v) { return v < 0.f ? 0.f : (v > 1.f ? 1.f : v); }
} // namespace

struct editor_t::impl_t final : detail::view_events_t, editor_state_t {
	const editor_spec_t& spec;
	listener_t* listener;
	int num_params;
	float values[max_params] = {};
	unsigned char cells[max_grid_rows][max_grid_cols] = {};
	char texts[max_texts][max_text_len] = {};
	float raw = 0.f; ///< unsnapped value of the knob being dragged
	detail::native_view_t* view = nullptr;
	int hover_ = -1;
	int active_ = -1;
	float last_y = 0.f;
	int held_note = -1;

	impl_t(const editor_spec_t& s, listener_t& l)
		: spec(s), listener(&l),
		  num_params(std::max(0, std::min(max_params, s.num_params))) {
		for (int i = 0; i < num_params; ++i)
			values[i] = clamp01(s.params[i].def);
		for (int r = 0; r < max_grid_rows; ++r)
			for (int c = 0; c < max_grid_cols; ++c)
				cells[r][c] = (unsigned char)s.skin.default_cell(r, c);
		for (int t = 0; t < max_texts; ++t)
			std::snprintf(texts[t], max_text_len, "%s", s.skin.default_text(t));
	}

	// ---- editor_state_t
	float value(int p) const override {
		return p >= 0 && p < num_params ? values[p] : 0.f;
	}
	void value_text(int p, char* out, std::size_t size) const override {
		if (!size) return;
		out[0] = 0;
		if (p < 0 || p >= num_params) return;
		const param_desc_t& d = spec.params[p];
		if (d.format) {
			d.format(values[p], out, size);
		} else if (d.steps >= 2 && d.options) {
			const char* o = d.options[widgets::step_index(values[p], d.steps)];
			std::size_t i = 0;
			for (; o && o[i] && i + 1 < size; ++i)
				out[i] = o[i];
			out[i] = 0;
		} else {
			listener->format_value(p, values[p], out, size);
		}
	}
	const param_desc_t& param(int p) const override { return spec.params[p]; }
	int hover() const override { return hover_; }
	int active() const override { return active_; }
	bool key_down(int note) const override {
		return held_note >= 0 && note == held_note;
	}
	int cell(int row, int col) const override {
		return in_grid(row, col) ? cells[row][col] : 0;
	}
	const char* text(int slot) const override {
		return slot >= 0 && slot < max_texts ? texts[slot] : "";
	}
	static bool in_grid(int row, int col) {
		return row >= 0 && row < max_grid_rows && col >= 0 &&
			   col < max_grid_cols;
	}

	// ---- helpers
	void repaint() {
		if (view) view->invalidate();
	}

	void on_render(canvas_t& c) override { spec.skin.draw(c, *this); }

	const control_t* ctl(int i) const {
		return i >= 0 && i < spec.skin.num_controls() ? &spec.skin.control(i)
													  : nullptr;
	}

	/** Topmost control under (x, y), or -1. */
	int hit(float x, float y) const {
		for (int i = spec.skin.num_controls() - 1; i >= 0; --i) {
			const control_t& c = spec.skin.control(i);
			if (c.bounds.contains(x, y)) return i;
		}
		return -1;
	}

	bool valid_param(const control_t& c) const {
		return c.param >= 0 && c.param < num_params;
	}

	/** One complete edit gesture setting `p` to `v`. */
	void edit_once(int p, float v) {
		values[p] = clamp01(v);
		listener->begin_edit(p);
		listener->perform_edit(p, values[p]);
		listener->end_edit(p);
	}

	void set_hover(int h) {
		if (h != hover_) {
			hover_ = h;
			repaint();
		}
	}

	void release_note() {
		if (held_note >= 0) {
			const int n = held_note;
			held_note = -1;
			listener->note_off(n);
		}
	}

	void play(const control_t& c, float x, float y) {
		float vel = 0.8f;
		const int n = widgets::keyboard_note_at(c, x, y, &vel);
		if (n == held_note) return;
		release_note();
		if (n >= 0) {
			held_note = n;
			listener->note_on(n, vel);
		}
		repaint();
	}

	void finish() {
		release_note();
		if (const control_t* c = ctl(active_);
			c && c->kind == control_kind_t::knob && valid_param(*c))
			listener->end_edit(c->param);
		active_ = -1;
	}

	// ---- view_events_t
	void on_mouse_down(float x, float y, bool dbl, bool) override {
		if (active_ >= 0) finish();
		const int i = hit(x, y);
		if (i < 0) return;
		const control_t& c = spec.skin.control(i);
		hover_ = i;
		switch (c.kind) {
		case control_kind_t::knob: {
			if (!valid_param(c)) break;
			const param_desc_t& d = spec.params[c.param];
			if (dbl) {
				edit_once(c.param, d.def);
				break;
			}
			active_ = i;
			last_y = y;
			raw = values[c.param];
			listener->begin_edit(c.param);
			break;
		}
		case control_kind_t::selector: {
			if (!valid_param(c)) break;
			const int steps = std::max(2, spec.params[c.param].steps);
			for (int k = 0; k < steps; ++k)
				if (widgets::selector_segment(c, steps, k).contains(x, y)) {
					edit_once(c.param, widgets::step_value(k, steps));
					break;
				}
			active_ = i;
			break;
		}
		case control_kind_t::toggle:
			if (!valid_param(c)) break;
			edit_once(c.param, values[c.param] >= 0.5f ? 0.f : 1.f);
			active_ = i;
			break;
		case control_kind_t::keyboard:
			active_ = i;
			play(c, x, y);
			break;
		case control_kind_t::grid:
			for (int r = 0; r < c.rows; ++r)
				for (int k = 0; k < c.cols; ++k)
					if (widgets::grid_cell(c, r, k).contains(x, y))
						listener->cell_clicked(r, k);
			active_ = i;
			break;
		}
		repaint();
	}

	void on_mouse_move(float x, float y, bool fine) override {
		const control_t* c = ctl(active_);
		if (!c) {
			set_hover(hit(x, y));
			return;
		}
		if (c->kind == control_kind_t::keyboard) {
			play(*c, x, y);
			return;
		}
		if (c->kind != control_kind_t::knob || !valid_param(*c)) return;
		// About 200 px of travel for the full range; a tenth of that in fine
		// mode.
		const int p = c->param;
		raw = clamp01(raw + (last_y - y) / 200.f * (fine ? 0.1f : 1.f));
		last_y = y;
		const int steps = spec.params[p].steps;
		const float v = steps >= 2 ? widgets::step_value(
										 widgets::step_index(raw, steps), steps)
								   : raw;
		if (v != values[p]) {
			values[p] = v;
			listener->perform_edit(p, v);
			repaint();
		}
	}

	void on_mouse_up(float x, float y) override {
		finish();
		hover_ = hit(x, y);
		repaint();
	}

	void on_mouse_leave() override {
		const control_t* c = ctl(active_);
		if (c && c->kind == control_kind_t::keyboard) {
			release_note();
			active_ = -1;
			repaint();
		}
		if (active_ < 0) set_hover(-1);
	}

	void on_mouse_cancel() override {
		finish();
		set_hover(-1);
		repaint();
	}
};

platform_t native_platform() {
#if defined(__APPLE__)
	return platform_t::cocoa;
#elif defined(_WIN32)
	return platform_t::win32;
#else
	return platform_t::x11;
#endif
}

editor_t::editor_t(const editor_spec_t& spec, listener_t& listener)
	: m(new impl_t(spec, listener)) {}

editor_t::~editor_t() {
	detach();
	delete m;
}

int editor_t::width() const { return m->spec.skin.width(); }
int editor_t::height() const { return m->spec.skin.height(); }

bool editor_t::attach(void* parent) {
	detach();
	m->view = detail::create_view(parent, *m, width(), height());
	return m->view != nullptr;
}

void editor_t::detach() {
	m->finish();
	delete m->view;
	m->view = nullptr;
	m->hover_ = m->active_ = -1;
}

bool editor_t::attached() const { return m->view != nullptr; }

void editor_t::set_param(int index, float normalized) {
	if (index < 0 || index >= m->num_params) return;
	const float v = clamp01(normalized);
	if (v == m->values[index]) return;
	m->values[index] = v;
	m->repaint();
}

float editor_t::param(int index) const {
	return index >= 0 && index < m->num_params ? m->values[index] : 0.f;
}

void editor_t::set_cell(int row, int col, int value) {
	if (!impl_t::in_grid(row, col) || m->cells[row][col] == value) return;
	m->cells[row][col] = (unsigned char)value;
	m->repaint();
}

int editor_t::cell(int row, int col) const { return m->cell(row, col); }

void editor_t::set_text(int slot, const char* text) {
	if (slot < 0 || slot >= max_texts || !text) return;
	if (std::strncmp(m->texts[slot], text, max_text_len - 1) == 0) return;
	std::snprintf(m->texts[slot], max_text_len, "%s", text);
	m->repaint();
}

void* editor_t::native_handle() const {
	return m->view ? m->view->handle() : nullptr;
}

void editor_t::idle() {
	if (m->view) m->view->idle();
}

int editor_t::fd() const { return m->view ? m->view->fd() : -1; }

} // namespace rvx::ui
