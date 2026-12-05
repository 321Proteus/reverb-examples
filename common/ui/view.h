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

#include "rvx/canvas.h"

namespace rvx::ui::detail {

/** Callbacks from the native view into the editor. */
class view_events_t {
public:
	/**
	 * Paints the whole editor into `c`, which the backend created with the
	 * skin's logical size and its current scale.
	 */
	virtual void on_render(canvas_t& c) = 0;
	/** Left button pressed; `dbl` for the second press of a double click. */
	virtual void on_mouse_down(float x, float y, bool dbl, bool fine) = 0;
	/** Pointer moved (with or without the button held). */
	virtual void on_mouse_move(float x, float y, bool fine) = 0;
	virtual void on_mouse_up(float x, float y) = 0;
	/** Pointer left the view. */
	virtual void on_mouse_leave() = 0;
	/** The press was interrupted (lost mouse capture): release everything. */
	virtual void on_mouse_cancel() = 0;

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
	/** The native child: NSView*, HWND or an X11 Window cast to void*. */
	virtual void* handle() const = 0;
};

/** Backend factory: a width x height child of `parent`, or nullptr. */
native_view_t* create_view(
	void* parent, view_events_t& events, int width, int height);

} // namespace rvx::ui::detail
