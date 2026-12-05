/**
 * @file lv2_ui.h
 * @brief Helpers for the LV2 UI binaries: the features a UI gets
 * (ui:parent, urid:map, ui:resize, ui:touch), writing to the plugin's ports
 * through write_function, and an editor listener that maps the editor's
 * parameters onto a run of control ports.
 */
#pragma once

#include "rvx/lv2_glue.h"
#include "rvx/lv2_range.h"
#include "rvx/ui.h"

#include <lv2/atom/atom.h>
#include <lv2/ui/ui.h>

#include <cstdint>

namespace rvx::lv2 {

/** What the host gave the UI, and the way back to the plugin. */
struct ui_host_t {
	LV2UI_Write_Function write = nullptr;
	LV2UI_Controller controller = nullptr;
	void* parent = nullptr;			///< ui:parent: NSView*, HWND or X11 Window
	LV2_URID_Map* map = nullptr;	///< urid:map
	LV2UI_Resize* resize = nullptr; ///< ui:resize, optional
	LV2UI_Touch* touch = nullptr;	///< ui:touch, optional
	LV2_URID event_transfer = 0;	///< atom:eventTransfer

	/** False when a required feature (ui:parent, urid:map) is missing. */
	bool init(LV2UI_Write_Function w, LV2UI_Controller c,
		const LV2_Feature* const* features) {
		write = w;
		controller = c;
		parent = find_feature(features, LV2_UI__parent);
		map = (LV2_URID_Map*)find_feature(features, LV2_URID__map);
		resize = (LV2UI_Resize*)find_feature(features, LV2_UI__resize);
		touch = (LV2UI_Touch*)find_feature(features, LV2_UI__touch);
		if (map)
			event_transfer = map->map(map->handle, LV2_ATOM__eventTransfer);
		return write && parent && map;
	}

	/** Tells the host the editor's size. */
	void size(int w, int h) const {
		if (resize) resize->ui_resize(resize->handle, w, h);
	}
	/** Writes a control port (ui:floatProtocol, format 0). */
	void control(std::uint32_t port, float v) const {
		write(controller, port, sizeof(v), 0, &v);
	}
	/** Sends an atom to an atom input port (atom:eventTransfer). */
	void atom(std::uint32_t port, const LV2_Atom* a) const {
		write(controller, port, std::uint32_t(sizeof(LV2_Atom) + a->size),
			event_transfer, a);
	}
	/** Gesture start/end on a port (ui:touch), so hosts can record it. */
	void grab(std::uint32_t port, bool grabbed) const {
		if (touch) touch->touch(touch->handle, port, grabbed);
	}
};

/**
 * Editor listener for editors whose parameters 0..n-1 are the control ports
 * first_port..first_port+n-1: edits become port writes in plain units.
 */
struct control_listener_t : ui::listener_t {
	ui_host_t& host;
	std::uint32_t first_port;
	const range_t* ranges;

	control_listener_t(ui_host_t& h, std::uint32_t first, const range_t* r)
		: host(h), first_port(first), ranges(r) {}

	void begin_edit(int i) override { host.grab(first_port + i, true); }
	void perform_edit(int i, float norm) override {
		host.control(first_port + i, ranges[i].from_norm(norm));
	}
	void end_edit(int i) override { host.grab(first_port + i, false); }
};

} // namespace rvx::lv2
