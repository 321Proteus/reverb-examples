/**
 * @file view.cpp
 * @brief IPlugView that embeds rvx::ui::editor_t in the host's parent window.
 */
#include "rvx/vst3.h"

#include "pluginterfaces/base/ustring.h"

#include <algorithm>
#include <cstring>

#if defined(__APPLE__)
#include <CoreFoundation/CoreFoundation.h>
#elif defined(_WIN32)
#include <windows.h>
#endif

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace rvx::vst3 {

namespace {

constexpr double tick_seconds = 0.030;

/** Platform type string the host must pass to attached() on this build. */
FIDString native_type() {
	switch (rvx::ui::native_platform()) {
	case rvx::ui::platform_t::cocoa: return kPlatformTypeNSView;
	case rvx::ui::platform_t::win32: return kPlatformTypeHWND;
	default:						 return kPlatformTypeX11EmbedWindowID;
	}
}

#if defined(_WIN32)
std::vector<editor_view_t*> g_timed_views;

/** @brief SetTimer callback: ticks every view that has a running timer. */
void CALLBACK win_timer_proc(HWND, UINT, UINT_PTR, DWORD) {
	std::vector<editor_view_t*> copy = g_timed_views;
	for (editor_view_t* v : copy)
		v->tick();
}
UINT_PTR g_win_timer = 0;
#endif

} // namespace

editor_view_t::editor_view_t(
	controller_base_t* c, const rvx::ui::editor_spec_t& spec)
	: controller(c), editor(spec, *this), num_params(spec.num_params) {
	for (int i = 0; i < spec.num_params; ++i)
		editor.set_param(i, (float)controller->getParamNormalized((ParamID)i));
	controller->add_view(this);
}

editor_view_t::~editor_view_t() {
	close();
	controller->remove_view(this);
}

/** @brief Stops ticking and destroys the child view (releasing held keys). */
void editor_view_t::close() {
	stop_timer();
	if (!editor.attached()) return;
	editor.detach();
	controller->on_editor_closed();
}

void editor_view_t::set_param(int index, float normalized) {
	if (index >= 0 && index < num_params) editor.set_param(index, normalized);
}

void editor_view_t::tick() { editor.idle(); }

tresult PLUGIN_API editor_view_t::isPlatformTypeSupported(FIDString type) {
	return type && std::strcmp(type, native_type()) == 0 ? kResultTrue
														 : kResultFalse;
}

tresult PLUGIN_API editor_view_t::attached(void* parent, FIDString type) {
	if (!parent || isPlatformTypeSupported(type) != kResultTrue)
		return kResultFalse;
	if (!editor.attach(parent)) return kResultFalse;
	start_timer();
	return kResultOk;
}

tresult PLUGIN_API editor_view_t::removed() {
	close();
	return kResultOk;
}

tresult PLUGIN_API editor_view_t::getSize(ViewRect* size) {
	if (!size) return kInvalidArgument;
	*size = ViewRect(0, 0, editor.width(), editor.height());
	return kResultOk;
}

tresult PLUGIN_API editor_view_t::onSize(ViewRect*) { return kResultOk; }

tresult PLUGIN_API editor_view_t::checkSizeConstraint(ViewRect* rect) {
	if (!rect) return kInvalidArgument;
	*rect = ViewRect(rect->left, rect->top, rect->left + editor.width(),
		rect->top + editor.height());
	return kResultOk;
}

tresult PLUGIN_API editor_view_t::setFrame(IPlugFrame* f) {
	if (!f) stop_timer();
	frame = f;
	return kResultTrue;
}

void editor_view_t::begin_edit(int index) {
	controller->beginEdit((ParamID)index);
}

void editor_view_t::perform_edit(int index, float normalized) {
	controller->setParamNormalized((ParamID)index, normalized);
	controller->performEdit((ParamID)index, normalized);
}

void editor_view_t::end_edit(int index) { controller->endEdit((ParamID)index); }

void editor_view_t::note_on(int key, float velocity) {
	controller->on_note(key, velocity, true);
}

void editor_view_t::note_off(int key) { controller->on_note(key, 0.f, false); }

void editor_view_t::format_value(
	int index, float normalized, char* out, std::size_t size) {
	String128 text = {};
	controller->getParamStringByValue((ParamID)index, normalized, text);
	std::size_t n = 0;
	for (; n + 1 < size && text[n]; ++n)
		out[n] = text[n] < 0x80 ? (char)text[n] : '?';
	if (size) out[n] = 0;
}

#if defined(__APPLE__)

void editor_view_t::start_timer() {
	if (timer) return;
	CFRunLoopTimerContext ctx = { 0, this, nullptr, nullptr, nullptr };
	CFRunLoopTimerRef t = CFRunLoopTimerCreate(
		kCFAllocatorDefault, CFAbsoluteTimeGetCurrent() + tick_seconds,
		tick_seconds, 0, 0,
		[](CFRunLoopTimerRef, void* info) {
			static_cast<editor_view_t*>(info)->tick();
		},
		&ctx);
	CFRunLoopAddTimer(CFRunLoopGetCurrent(), t, kCFRunLoopCommonModes);
	timer = (void*)t;
}

void editor_view_t::stop_timer() {
	if (!timer) return;
	CFRunLoopTimerRef t = (CFRunLoopTimerRef)timer;
	CFRunLoopTimerInvalidate(t);
	CFRelease(t);
	timer = nullptr;
}

#elif defined(_WIN32)

void editor_view_t::start_timer() {
	if (timer) return;
	timer = this;
	g_timed_views.push_back(this);
	if (!g_win_timer)
		g_win_timer =
			SetTimer(nullptr, 0, (UINT)(tick_seconds * 1000), win_timer_proc);
}

void editor_view_t::stop_timer() {
	if (!timer) return;
	timer = nullptr;
	g_timed_views.erase(
		std::remove(g_timed_views.begin(), g_timed_views.end(), this),
		g_timed_views.end());
	if (g_timed_views.empty() && g_win_timer) {
		KillTimer(nullptr, g_win_timer);
		g_win_timer = 0;
	}
}

#else

void editor_view_t::start_timer() {
	if (timer || !frame) return;
	Linux::IRunLoop* loop = nullptr;
	if (frame->queryInterface(Linux::IRunLoop::iid, (void**)&loop) !=
			kResultOk ||
		!loop)
		return;
	if (editor.fd() >= 0)
		loop->registerEventHandler(
			static_cast<Linux::IEventHandler*>(this), editor.fd());
	loop->registerTimer(static_cast<Linux::ITimerHandler*>(this),
		(Linux::TimerInterval)(tick_seconds * 1000));
	timer = loop; // keeps the reference taken by queryInterface
}

void editor_view_t::stop_timer() {
	if (!timer) return;
	Linux::IRunLoop* loop = static_cast<Linux::IRunLoop*>(timer);
	timer = nullptr;
	loop->unregisterTimer(static_cast<Linux::ITimerHandler*>(this));
	loop->unregisterEventHandler(static_cast<Linux::IEventHandler*>(this));
	loop->release();
}

#endif

} // namespace rvx::vst3
