/**
 * @file view.h
 * @brief Internal interface between editor.cpp and the per-OS view backends.
 *
 * The editor implements view_events_t; a backend (view_cocoa.mm,
 * view_win32.cpp or view_x11.cpp) implements native_view_t and the factory
 * create_view(). Mouse coordinates are logical pixels with the origin at the
 * top-left of the view.
 */
#pragma once

#include "canvas.h"

namespace rvx::ui::detail {

/** Callbacks from the native view into the editor. */
class view_events_t {
public:
	/**
	 * Paints the whole editor. `c` is already sized
	 * editor_t::width*scale x editor_t::height*scale physical pixels.
	 */
	virtual void on_render(canvas_t& c, int scale) = 0;
	/** Left button pressed; `dbl` for the second press of a double click. */
	virtual void on_mouse_down(float x, float y, bool dbl, bool fine) = 0;
	/** Pointer moved (with or without the button held). */
	virtual void on_mouse_move(float x, float y, bool fine) = 0;
	virtual void on_mouse_up(float x, float y) = 0;
	/** Pointer left the view. */
	virtual void on_mouse_leave() = 0;

protected:
	~view_events_t() = default;
};

/** A native child view showing the canvas. */
class native_view_t {
public:
	virtual ~native_view_t() = default;
	/** Content changed: re-render and repaint (now or at the next idle()). */
	virtual void invalidate() = 0;
	/** Periodic tick; the X11 backend pumps events here. */
	virtual void idle() {}
	/** Event fd, or -1. */
	virtual int fd() const { return -1; }
};

/** Backend factory: a child of `parent`, or nullptr on failure. */
native_view_t* create_view(void* parent, view_events_t& events);

} // namespace rvx::ui::detail
