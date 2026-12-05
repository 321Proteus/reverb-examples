/**
 * @file pump_ui.cpp
 * @brief Pump's UI binary: the rvx editor with Pump's skin, embedded in the
 * host's ui:parent. Exports lv2ui_descriptor only.
 *
 * Knob edits go to the control ports through write_function (with ui:touch
 * gestures when the host has it). port_event brings back control values,
 * the two meters (ui:portNotification) and the notify port's patch:Set
 * messages with the synced release time and the host tempo, which the UI
 * asks for with a patch:Get when it opens. ui:idleInterface drives the
 * editor (and, on X11, its event loop).
 */
#include "pump_ports.h"

#include "rvx/lv2_ui.h"
#include "rvx/ui.h"

#include <lv2/atom/forge.h>
#include <lv2/atom/util.h>
#include <lv2/patch/patch.h>
#include <lv2/ui/ui.h>

#include <cstdio>
#include <memory>
#include <new>

RVX_DECLARE_EDITOR_SPEC(pump);

namespace rvx::pump {

namespace {

/** One open Pump UI. */
struct pump_ui_t {
	lv2::ui_host_t host;
	std::unique_ptr<lv2::control_listener_t> listener;
	std::unique_ptr<ui::editor_t> editor;
	LV2_Atom_Forge forge = {};
	LV2_URID patch_get = 0, patch_set = 0, patch_property = 0, patch_value = 0;
	LV2_URID release_time = 0, tempo = 0, atom_float = 0;

	/** patch:Get to the control port: the plugin answers on notify. */
	void ask_plugin() {
		alignas(8) std::uint8_t buf[128];
		lv2_atom_forge_set_buffer(&forge, buf, sizeof(buf));
		LV2_Atom_Forge_Frame frame;
		if (!lv2_atom_forge_object(&forge, &frame, 0, patch_get)) return;
		lv2_atom_forge_pop(&forge, &frame);
		host.atom(p_control, (const LV2_Atom*)buf);
	}

	void on_notify(const LV2_Atom* atom) {
		if (!lv2_atom_forge_is_object_type(&forge, atom->type)) return;
		const auto* obj = (const LV2_Atom_Object*)atom;
		if (obj->body.otype != patch_set) return;
		const LV2_Atom* property = nullptr;
		const LV2_Atom* value = nullptr;
		lv2_atom_object_get(
			obj, patch_property, &property, patch_value, &value, 0);
		if (!property || !value || value->type != atom_float) return;
		const LV2_URID key = ((const LV2_Atom_URID*)property)->body;
		const float v = ((const LV2_Atom_Float*)value)->body;
		char text[32];
		if (key == tempo) {
			std::snprintf(text, sizeof(text), "%.1f", v);
			editor->set_text(0, text);
		} else if (key == release_time) {
			std::snprintf(text, sizeof(text), "%.0f", v);
			editor->set_text(1, text);
		}
	}
};

LV2UI_Handle instantiate(const LV2UI_Descriptor* descriptor,
	const char* plugin_uri, const char* bundle_path,
	LV2UI_Write_Function write_function, LV2UI_Controller controller,
	LV2UI_Widget* widget, const LV2_Feature* const* features) {
	auto* self = new (std::nothrow) pump_ui_t;
	if (!self) return nullptr;
	if (!self->host.init(write_function, controller, features)) {
		delete self; // ui:parent and urid:map are required
		return nullptr;
	}
	LV2_URID_Map* m = self->host.map;
	auto u = [m](const char* uri) { return m->map(m->handle, uri); };
	self->patch_get = u(LV2_PATCH__Get);
	self->patch_set = u(LV2_PATCH__Set);
	self->patch_property = u(LV2_PATCH__property);
	self->patch_value = u(LV2_PATCH__value);
	self->release_time = u(PUMP__releaseTime);
	self->tempo = u(PUMP__tempo);
	self->atom_float = u(LV2_ATOM__Float);
	lv2_atom_forge_init(&self->forge, m);

	self->listener.reset(
		new lv2::control_listener_t(self->host, first_editor_port, ranges));
	self->editor.reset(
		new ui::editor_t(rvx_editor_spec_pump(), *self->listener));
	if (!self->editor->attach(self->host.parent)) {
		delete self;
		return nullptr;
	}
	self->host.size(self->editor->width(), self->editor->height());
	*widget = self->editor->native_handle();
	self->ask_plugin();
	return self;
}

void cleanup(LV2UI_Handle h) { delete (pump_ui_t*)h; }

void port_event(LV2UI_Handle h, std::uint32_t port, std::uint32_t size,
	std::uint32_t format, const void* buffer) {
	auto* self = (pump_ui_t*)h;
	if (format == 0 && size == sizeof(float)) {
		const int i = int(port) - int(first_editor_port);
		if (i >= 0 && i < num_editor_params)
			self->editor->set_param(
				i, ranges[i].to_norm(*(const float*)buffer));
	} else if (format == self->host.event_transfer && port == p_notify)
		self->on_notify((const LV2_Atom*)buffer);
}

int idle(LV2UI_Handle h) {
	((pump_ui_t*)h)->editor->idle();
	return 0;
}

const LV2UI_Idle_Interface idle_interface = { idle };

const void* extension_data(const char* uri) {
	if (!std::strcmp(uri, LV2_UI__idleInterface)) return &idle_interface;
	return nullptr;
}

const LV2UI_Descriptor descriptor = {
	PUMP_UI_URI,
	instantiate,
	cleanup,
	port_event,
	extension_data,
};

} // namespace

} // namespace rvx::pump

LV2_SYMBOL_EXPORT const LV2UI_Descriptor* lv2ui_descriptor(
	std::uint32_t index) {
	return index == 0 ? &rvx::pump::descriptor : nullptr;
}
