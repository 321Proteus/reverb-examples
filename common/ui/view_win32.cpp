/**
 * @file view_win32.cpp
 * @brief Windows backend: a child HWND of the host window with a window
 * class unique to this module, painted from the canvas with SetDIBitsToDevice.
 */
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "view.h"

#include <cwchar>
#include <memory>

namespace rvx::ui::detail {

namespace {

char g_anchor;
int g_refs = 0;
wchar_t g_class_name[96];

struct win_view_t final : native_view_t {
	HWND hwnd = nullptr;
	view_events_t* ev = nullptr;
	std::unique_ptr<canvas_t> cv;
	int w = 0, h = 0;
	bool stale = true;
	bool tracking = false;

	void* handle() const override { return hwnd; }

	~win_view_t() override {
		if (hwnd) {
			SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
			DestroyWindow(hwnd);
		}
		if (--g_refs == 0) {
			HMODULE m = nullptr;
			GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
								   GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
				reinterpret_cast<LPCWSTR>(&g_anchor), &m);
			UnregisterClassW(g_class_name, m);
		}
	}

	void invalidate() override {
		stale = true;
		if (hwnd) InvalidateRect(hwnd, nullptr, FALSE);
	}

	void paint() {
		PAINTSTRUCT ps;
		HDC dc = BeginPaint(hwnd, &ps);
		if (!cv) cv = std::make_unique<canvas_t>(w, h, 1);
		if (stale) {
			ev->on_render(*cv);
			stale = false;
		}
		BITMAPINFO bi = {};
		bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
		bi.bmiHeader.biWidth = w;
		bi.bmiHeader.biHeight = -h; // top-down
		bi.bmiHeader.biPlanes = 1;
		bi.bmiHeader.biBitCount = 32;
		bi.bmiHeader.biCompression = BI_RGB;
		SetDIBitsToDevice(dc, 0, 0, static_cast<DWORD>(w),
			static_cast<DWORD>(h), 0, 0, 0, static_cast<UINT>(h), cv->pixels(),
			&bi, DIB_RGB_COLORS);
		EndPaint(hwnd, &ps);
	}
};

LRESULT CALLBACK wnd_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
	if (msg == WM_NCCREATE)
		SetWindowLongPtrW(h, GWLP_USERDATA,
			reinterpret_cast<LONG_PTR>(
				reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams));
	auto* v =
		reinterpret_cast<win_view_t*>(GetWindowLongPtrW(h, GWLP_USERDATA));
	if (!v) return DefWindowProcW(h, msg, wp, lp);
	const float x = static_cast<float>(static_cast<short>(LOWORD(lp)));
	const float y = static_cast<float>(static_cast<short>(HIWORD(lp)));
	const bool fine = (wp & (MK_SHIFT | MK_CONTROL)) != 0;
	switch (msg) {
	case WM_ERASEBKGND:	 return 1;
	case WM_PAINT:		 v->paint(); return 0;
	case WM_LBUTTONDOWN:
	case WM_LBUTTONDBLCLK:
		SetCapture(h);
		v->ev->on_mouse_down(x, y, msg == WM_LBUTTONDBLCLK, fine);
		return 0;
	case WM_MOUSEMOVE:
		if (!v->tracking) {
			TRACKMOUSEEVENT t = { sizeof t, TME_LEAVE, h, 0 };
			TrackMouseEvent(&t);
			v->tracking = true;
		}
		v->ev->on_mouse_move(x, y, fine);
		return 0;
	case WM_LBUTTONUP:
		if (GetCapture() == h) ReleaseCapture();
		v->ev->on_mouse_up(x, y);
		return 0;
	case WM_CAPTURECHANGED: v->ev->on_mouse_cancel(); return 0;
	case WM_MOUSELEAVE:
		v->tracking = false;
		v->ev->on_mouse_leave();
		return 0;
	default: return DefWindowProcW(h, msg, wp, lp);
	}
}

HINSTANCE module_handle() {
	HMODULE m = nullptr;
	GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
						   GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
		reinterpret_cast<LPCWSTR>(&g_anchor), &m);
	return m;
}

} // namespace

native_view_t* create_view(
	void* parent, view_events_t& events, int width, int height) {
	if (!parent) return nullptr;
	HINSTANCE inst = module_handle();
	if (g_refs == 0) {
		std::swprintf(g_class_name,
			sizeof g_class_name / sizeof g_class_name[0], L"RvxView_%p_%p",
			static_cast<void*>(inst), static_cast<void*>(&g_anchor));
		WNDCLASSEXW wc = {};
		wc.cbSize = sizeof wc;
		wc.style = CS_DBLCLKS;
		wc.lpfnWndProc = wnd_proc;
		wc.hInstance = inst;
		wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
		wc.lpszClassName = g_class_name;
		if (!RegisterClassExW(&wc)) return nullptr;
	}
	auto* v = new win_view_t;
	++g_refs; // the destructor releases it
	v->ev = &events;
	v->w = width;
	v->h = height;
	v->hwnd = CreateWindowExW(0, g_class_name, L"", WS_CHILD | WS_VISIBLE, 0, 0,
		width, height, static_cast<HWND>(parent), nullptr, inst, v);
	if (!v->hwnd) {
		delete v;
		return nullptr;
	}
	return v;
}

} // namespace rvx::ui::detail
