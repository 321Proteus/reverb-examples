/**
 * @file view_x11.cpp
 * @brief Linux backend: a child window on a private Xlib connection, blitted
 * with XPutImage; events are pumped from idle().
 */
#include "view.h"

#include <X11/Xlib.h>
#include <X11/Xutil.h>

#include <cstdint>
#include <cstdlib>
#include <memory>

namespace rvx::ui::detail {

namespace {

struct x11_view_t final : native_view_t {
	Display* dpy = nullptr;
	Window win = 0;
	GC gc = nullptr;
	Visual* visual = nullptr;
	int depth = 24;
	view_events_t* ev = nullptr;
	std::unique_ptr<canvas_t> cv;
	int w = 0, h = 0;
	bool stale = true;
	bool in_idle = false;
	Time last_click = 0;
	int click_x = 0, click_y = 0;

	void* handle() const override {
		return reinterpret_cast<void*>(static_cast<std::uintptr_t>(win));
	}

	~x11_view_t() override {
		if (dpy) {
			if (gc) XFreeGC(dpy, gc);
			if (win) XDestroyWindow(dpy, win);
			XFlush(dpy);
			XCloseDisplay(dpy);
		}
	}

	void paint() {
		if (!cv) cv = std::make_unique<canvas_t>(w, h, 1);
		if (stale) {
			ev->on_render(*cv);
			stale = false;
		}
		XImage* im = XCreateImage(dpy, visual, static_cast<unsigned>(depth),
			ZPixmap, 0, reinterpret_cast<char*>(cv->pixels()),
			static_cast<unsigned>(w), static_cast<unsigned>(h), 32, w * 4);
		if (!im) return;
		XPutImage(dpy, win, gc, im, 0, 0, 0, 0, static_cast<unsigned>(w),
			static_cast<unsigned>(h));
		im->data = nullptr; // owned by the canvas
		XDestroyImage(im);
		XFlush(dpy);
	}

	void invalidate() override {
		stale = true;
		if (!in_idle) paint();
	}

	void handle(const XEvent& e) {
		switch (e.type) {
		case Expose:
			if (e.xexpose.count == 0)
				stale = true; // repainted once after the drain
			break;
		case ButtonPress:
			if (e.xbutton.button != Button1) break;
			{
				const bool dbl = e.xbutton.time - last_click < 400 &&
								 std::abs(e.xbutton.x - click_x) < 5 &&
								 std::abs(e.xbutton.y - click_y) < 5;
				last_click = dbl ? 0 : e.xbutton.time;
				click_x = e.xbutton.x;
				click_y = e.xbutton.y;
				ev->on_mouse_down(static_cast<float>(e.xbutton.x),
					static_cast<float>(e.xbutton.y), dbl,
					(e.xbutton.state & (ShiftMask | ControlMask)) != 0);
			}
			break;
		case MotionNotify:
			ev->on_mouse_move(static_cast<float>(e.xmotion.x),
				static_cast<float>(e.xmotion.y),
				(e.xmotion.state & (ShiftMask | ControlMask)) != 0);
			break;
		case ButtonRelease:
			if (e.xbutton.button == Button1)
				ev->on_mouse_up(static_cast<float>(e.xbutton.x),
					static_cast<float>(e.xbutton.y));
			break;
		case LeaveNotify: ev->on_mouse_leave(); break;
		default:		  break;
		}
	}

	void idle() override {
		in_idle = true;
		while (XPending(dpy)) {
			XEvent e;
			XNextEvent(dpy, &e);
			handle(e);
		}
		in_idle = false;
		if (stale) paint();
	}

	int fd() const override { return ConnectionNumber(dpy); }
};

} // namespace

native_view_t* create_view(
	void* parent, view_events_t& events, int width, int height) {
	if (!parent) return nullptr;
	Display* dpy = XOpenDisplay(nullptr);
	if (!dpy) return nullptr;
	const Window par =
		static_cast<Window>(reinterpret_cast<std::uintptr_t>(parent));
	XWindowAttributes pa;
	if (!XGetWindowAttributes(dpy, par, &pa) ||
		(pa.depth != 24 && pa.depth != 32) || pa.visual->c_class != TrueColor ||
		pa.visual->red_mask != 0xff0000 || pa.visual->green_mask != 0x00ff00 ||
		pa.visual->blue_mask != 0x0000ff) {
		XCloseDisplay(dpy);
		return nullptr;
	}
	auto* v = new x11_view_t;
	v->dpy = dpy;
	v->ev = &events;
	v->w = width;
	v->h = height;
	v->visual = pa.visual;
	v->depth = pa.depth;
	v->win = XCreateSimpleWindow(dpy, par, 0, 0, static_cast<unsigned>(width),
		static_cast<unsigned>(height), 0, 0, 0);
	if (!v->win) {
		delete v;
		return nullptr;
	}
	v->gc = XCreateGC(dpy, v->win, 0, nullptr);
	XSelectInput(dpy, v->win,
		ExposureMask | ButtonPressMask | ButtonReleaseMask | PointerMotionMask |
			LeaveWindowMask);
	XMapWindow(dpy, v->win);
	XFlush(dpy);
	return v;
}

} // namespace rvx::ui::detail
