/**
 * @file editor.cpp
 * @brief editor_t: parameter state and mouse interaction; painting is done
 * by panel.cpp and the window by the platform backend (view.h).
 */
#include "rvx/ui.h"

#include "panel.h"
#include "view.h"

#include <algorithm>

namespace rvx::ui {

struct editor_t::impl_t final : detail::view_events_t {
	editor_desc_t desc;
	listener_t* listener;
	float values[4] = {};
	detail::native_view_t* view = nullptr;
	int hover = -1;
	int active = -1;
	float last_y = 0.f;

	impl_t(const editor_desc_t& d, listener_t& l) : desc(d), listener(&l) {
		desc.num_params = std::max(0, std::min(4, desc.num_params));
		for (int i = 0; i < desc.num_params; ++i)
			values[i] = std::min(1.f, std::max(0.f, desc.defaults[i]));
	}

	void repaint() {
		if (view) view->invalidate();
	}

	void on_render(detail::canvas_t& c, int scale) override {
		detail::render_panel(c, scale, desc, values, hover, active, *listener);
	}

	void set_hover(int h) {
		if (h != hover) {
			hover = h;
			repaint();
		}
	}

	void on_mouse_down(float x, float y, bool dbl, bool) override {
		const int i = detail::knob_hit_test(desc.num_params, x, y);
		if (i < 0) return;
		if (dbl) {
			values[i] = std::min(1.f, std::max(0.f, desc.defaults[i]));
			listener->begin_edit(i);
			listener->perform_edit(i, values[i]);
			listener->end_edit(i);
			active = -1;
		} else {
			active = i;
			last_y = y;
			listener->begin_edit(i);
		}
		hover = i;
		repaint();
	}

	void on_mouse_move(float x, float y, bool fine) override {
		if (active < 0) {
			set_hover(detail::knob_hit_test(desc.num_params, x, y));
			return;
		}
		// About 200 px of travel for the full range; a tenth of that in fine
		// mode.
		const float delta = (last_y - y) / 200.f * (fine ? 0.1f : 1.f);
		last_y = y;
		const float v = std::min(1.f, std::max(0.f, values[active] + delta));
		if (v != values[active]) {
			values[active] = v;
			listener->perform_edit(active, v);
			repaint();
		}
	}

	void on_mouse_up(float x, float y) override {
		if (active < 0) return;
		const int i = active;
		active = -1;
		listener->end_edit(i);
		hover = detail::knob_hit_test(desc.num_params, x, y);
		repaint();
	}

	void on_mouse_leave() override {
		if (active < 0) set_hover(-1);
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

editor_t::editor_t(const editor_desc_t& desc, listener_t& listener)
	: m(new impl_t(desc, listener)) {}

editor_t::~editor_t() {
	detach();
	delete m;
}

bool editor_t::attach(void* parent) {
	detach();
	m->view = detail::create_view(parent, *m);
	return m->view != nullptr;
}

void editor_t::detach() {
	delete m->view;
	m->view = nullptr;
	m->hover = m->active = -1;
}

bool editor_t::attached() const { return m->view != nullptr; }

void editor_t::set_param(int index, float normalized) {
	if (index < 0 || index >= m->desc.num_params) return;
	const float v = std::min(1.f, std::max(0.f, normalized));
	if (v == m->values[index]) return;
	m->values[index] = v;
	m->repaint();
}

float editor_t::param(int index) const {
	return index >= 0 && index < m->desc.num_params ? m->values[index] : 0.f;
}

void editor_t::idle() {
	if (m->view) m->view->idle();
}

int editor_t::fd() const { return m->view ? m->view->fd() : -1; }

} // namespace rvx::ui
