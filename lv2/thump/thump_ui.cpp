/**
 * @file thump_ui.cpp
 * @brief Thump's UI binary, for Thump and Thump Mono: the rvx editor with
 * Thump's skin. Exports lv2ui_descriptor only.
 *
 * Knobs, the kit selector and the sequencer key write the control ports.
 * A click on a pad sends the whole pattern to the control port as a
 * patch:Set (an atom:Chunk, through atom:eventTransfer); the plugin answers
 * on its notify port with the pattern and its name, which also arrive when
 * the UI opens (patch:Get). The step output comes in as a port notification.
 */
#include "thump_ports.h"

#include "rvx/lv2_ui.h"
#include "rvx/ui.h"

#include <lv2/atom/forge.h>
#include <lv2/atom/util.h>
#include <lv2/patch/patch.h>
#include <lv2/ui/ui.h>

#include <memory>
#include <new>

RVX_DECLARE_EDITOR_SPEC(thump);

namespace rvx::thump {

namespace {

struct thump_ui_t;

/** Control edits go to ports; pad clicks become pattern messages. */
struct listener_t final : lv2::control_listener_t {
	thump_ui_t& ui;
	listener_t(thump_ui_t& u, lv2::ui_host_t& h)
		: control_listener_t(h, first_editor_port, thump::ranges), ui(u) {}
	void cell_clicked(int row, int col) override;
};

/** One open Thump UI. */
struct thump_ui_t {
	lv2::ui_host_t host;
	std::unique_ptr<listener_t> listener;
	std::unique_ptr<ui::editor_t> editor;
	LV2_Atom_Forge forge = {};
	LV2_URID patch_get = 0, patch_set = 0, patch_property = 0, patch_value = 0;
	LV2_URID pattern = 0, pattern_name = 0, atom_chunk = 0, atom_string = 0;

	/** Forges one patch message into a buffer and sends it to the plugin. */
	template <typename Body> void send(LV2_URID type, Body body) {
		alignas(8) std::uint8_t buf[256];
		lv2_atom_forge_set_buffer(&forge, buf, sizeof(buf));
		LV2_Atom_Forge_Frame frame;
		if (!lv2_atom_forge_object(&forge, &frame, 0, type)) return;
		body();
		lv2_atom_forge_pop(&forge, &frame);
		host.atom(p_control, (const LV2_Atom*)buf);
	}

	void ask_plugin() {
		send(patch_get, [] {});
	}

	/** patch:Set thump:pattern with the editor's cells. */
	void send_pattern() {
		std::uint8_t cells[num_drums * num_steps];
		for (int d = 0; d < num_drums; ++d)
			for (int s = 0; s < num_steps; ++s)
				cells[d * num_steps + s] = std::uint8_t(editor->cell(d, s));
		send(patch_set, [&] {
			lv2_atom_forge_key(&forge, patch_property);
			lv2_atom_forge_urid(&forge, pattern);
			lv2_atom_forge_key(&forge, patch_value);
			lv2_atom_forge_atom(&forge, sizeof(cells), atom_chunk);
			lv2_atom_forge_write(&forge, cells, sizeof(cells));
		});
	}

	void on_notify(const LV2_Atom* atom) {
		if (!lv2_atom_forge_is_object_type(&forge, atom->type)) return;
		const auto* obj = (const LV2_Atom_Object*)atom;
		if (obj->body.otype != patch_set) return;
		const LV2_Atom* property = nullptr;
		const LV2_Atom* value = nullptr;
		lv2_atom_object_get(
			obj, patch_property, &property, patch_value, &value, 0);
		if (!property || !value) return;
		const LV2_URID key = ((const LV2_Atom_URID*)property)->body;
		if (key == pattern && value->type == atom_chunk &&
			value->size == num_drums * num_steps) {
			const auto* cells = (const std::uint8_t*)(value + 1);
			for (int d = 0; d < num_drums; ++d)
				for (int s = 0; s < num_steps; ++s)
					editor->set_cell(d, s, cells[d * num_steps + s]);
		} else if (key == pattern_name && value->type == atom_string)
			editor->set_text(0, (const char*)(value + 1));
	}
};

void listener_t::cell_clicked(int row, int col) {
	ui.editor->set_cell(row, col, (ui.editor->cell(row, col) + 1) % 3);
	ui.send_pattern();
}

LV2UI_Handle instantiate(const LV2UI_Descriptor* descriptor,
	const char* plugin_uri, const char* bundle_path,
	LV2UI_Write_Function write_function, LV2UI_Controller controller,
	LV2UI_Widget* widget, const LV2_Feature* const* features) {
	auto* self = new (std::nothrow) thump_ui_t;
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
	self->pattern = u(THUMP__pattern);
	self->pattern_name = u(THUMP__patternName);
	self->atom_chunk = u(LV2_ATOM__Chunk);
	self->atom_string = u(LV2_ATOM__String);
	lv2_atom_forge_init(&self->forge, m);

	self->listener.reset(new listener_t(*self, self->host));
	self->editor.reset(
		new ui::editor_t(rvx_editor_spec_thump(), *self->listener));
	if (!self->editor->attach(self->host.parent)) {
		delete self;
		return nullptr;
	}
	self->host.size(self->editor->width(), self->editor->height());
	*widget = self->editor->native_handle();
	self->ask_plugin();
	return self;
}

void cleanup(LV2UI_Handle h) { delete (thump_ui_t*)h; }

void port_event(LV2UI_Handle h, std::uint32_t port, std::uint32_t size,
	std::uint32_t format, const void* buffer) {
	auto* self = (thump_ui_t*)h;
	if (format == 0 && size == sizeof(float)) {
		const int i = int(port) - int(first_editor_port);
		if (i >= 0 && i < num_editor_params)
			self->editor->set_param(
				i, ranges[i].to_norm(*(const float*)buffer));
	} else if (format == self->host.event_transfer && port == p_notify)
		self->on_notify((const LV2_Atom*)buffer);
}

int idle(LV2UI_Handle h) {
	((thump_ui_t*)h)->editor->idle();
	return 0;
}

const LV2UI_Idle_Interface idle_interface = { idle };

const void* extension_data(const char* uri) {
	if (!std::strcmp(uri, LV2_UI__idleInterface)) return &idle_interface;
	return nullptr;
}

const LV2UI_Descriptor descriptor = {
	THUMP_UI_URI,
	instantiate,
	cleanup,
	port_event,
	extension_data,
};

} // namespace

} // namespace rvx::thump

LV2_SYMBOL_EXPORT const LV2UI_Descriptor* lv2ui_descriptor(
	std::uint32_t index) {
	return index == 0 ? &rvx::thump::descriptor : nullptr;
}
