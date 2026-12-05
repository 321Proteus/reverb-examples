/**
 * @file ui.h
 * @brief Format-neutral plugin editor: a skin (layout + drawing, owned by
 * each plugin) on top of a shared software renderer, shown in the host's
 * parent window.
 *
 * Every example plugin's GUI is one rvx::ui::editor_t driven by the plugin's
 * skin_t. The format glue (VST2 AEffEditor, VST3 IPlugView, CLAP gui
 * extension) only forwards the parent window and the parameter traffic:
 *
 *   host -> plugin   editor.set_param(i, normalized)
 *   plugin <- user   listener_t::begin_edit / perform_edit / end_edit,
 *                    listener_t::note_on / note_off (keyboard controls),
 *                    listener_t::cell_clicked (grid controls)
 *   host -> plugin   editor.set_cell(row, col, v), editor.set_text(slot, s)
 *                    for state that is not a parameter (a step pattern, a
 *                    tempo readout)
 *
 * The parent is an NSView* on macOS, an HWND on Windows and an X11 Window
 * (an XID cast to void* through uintptr_t) on Linux. All calls are made on
 * the host's main/UI thread.
 */
#pragma once

#include <cstddef>
#include <cstdint>

namespace rvx::ui {

/** 0xRRGGBB */
using rgb_t = std::uint32_t;

/** Most parameters an editor shows (controls and read-only meters). */
constexpr int max_params = 16;
/** Size limits of the editor's cell grid (see control_kind_t::grid). */
constexpr int max_grid_rows = 8, max_grid_cols = 32;
/** Text slots (see editor_t::set_text) and their length with the NUL. */
constexpr int max_texts = 4, max_text_len = 64;

class canvas_t; // rvx/canvas.h

/** Writes the display text of a normalized value, e.g. "12.0 dB". */
using format_fn_t = void (*)(float normalized, char* out, std::size_t size);

/** One parameter as the editor sees it. */
struct param_desc_t {
	const char* label;
	float def;	   ///< normalized default (double-click resets)
	int steps = 0; ///< 0: continuous; n >= 2: n options, value i / (n - 1)
	const char* const* options = nullptr; ///< `steps` option names, or nullptr
	/**
	 * Value text shown by the editor. nullptr: the option name for discrete
	 * params, else listener_t::format_value(). Plugins can reuse it for the
	 * host's display string; the preview tool relies on it.
	 */
	format_fn_t format = nullptr;
};

/** Receives what the user does in the editor. */
struct listener_t {
	virtual ~listener_t() = default;
	virtual void begin_edit(int index) = 0;
	virtual void perform_edit(int index, float normalized) = 0;
	virtual void end_edit(int index) = 0;
	/** Text for a value whose param_desc_t has no `format` (default: empty). */
	virtual void format_value(
		int index, float normalized, char* out, std::size_t size) {
		if (size) out[0] = 0;
	}
	/** A keyboard control key was pressed (velocity 0..1). */
	virtual void note_on(int key, float velocity) {}
	/** A keyboard control key was released. */
	virtual void note_off(int key) {}
	/** A cell of a grid control was clicked. */
	virtual void cell_clicked(int row, int col) {}
};

/** Axis-aligned rectangle in logical pixels. */
struct rect_t {
	float x = 0, y = 0, w = 0, h = 0;
	bool contains(float px, float py) const {
		return px >= x && py >= y && px < x + w && py < y + h;
	}
};

enum class control_kind_t {
	knob,	  ///< vertical drag, shift/ctrl for fine, double-click = default
	selector, ///< row (or column) of `steps` segments; click picks one
	toggle,	  ///< click flips between 0 and 1
	keyboard, ///< piano keys; press/drag/release send note_on/note_off
	grid,	  ///< rows x cols cells; a click sends cell_clicked
};

/** An interactive area of a skin. The editor does hit-testing and dragging. */
struct control_t {
	control_kind_t kind;
	int param; ///< parameter index; -1 for keyboard
	rect_t bounds;
	bool vertical = false; ///< selector: segments stacked top to bottom
	int first_note =
		48; ///< keyboard: MIDI note of the leftmost key (a C or an F)
	int num_white = 15; ///< keyboard: number of white keys
	int rows = 0;		///< grid: rows (at most max_grid_rows)
	int cols = 0;		///< grid: columns (at most max_grid_cols)
};

/** What a skin needs to draw one frame. */
class editor_state_t {
public:
	virtual float value(int param) const = 0;
	/** Display text of the current value (see param_desc_t::format). */
	virtual void value_text(int param, char* out, std::size_t size) const = 0;
	virtual const param_desc_t& param(int index) const = 0;
	/** Control under the pointer, or -1. */
	virtual int hover() const = 0;
	/** Control being pressed/dragged, or -1. */
	virtual int active() const = 0;
	/** True while `note` is held down on a keyboard control. */
	virtual bool key_down(int note) const = 0;
	/** Value of a grid cell (see editor_t::set_cell). */
	virtual int cell(int row, int col) const { return 0; }
	/** Text of a slot (see editor_t::set_text), never null. */
	virtual const char* text(int slot) const { return ""; }

protected:
	~editor_state_t() = default;
};

/**
 * @brief The look of one plugin: its size, its controls and how it draws.
 * Implemented in each plugin's skin.cpp with the helpers of rvx/canvas.h and
 * rvx/widgets.h. Must not depend on the plugin SDK (the preview tool links
 * every skin).
 */
class skin_t {
public:
	virtual ~skin_t() = default;
	/** Size in logical pixels. */
	virtual int width() const = 0;
	virtual int height() const = 0;
	virtual int num_controls() const = 0;
	virtual const control_t& control(int index) const = 0;
	/** Draws the whole editor. `c` takes logical coordinates. */
	virtual void draw(canvas_t& c, const editor_state_t& s) const = 0;
	/** Grid cell value until the host sets one (also used by the preview). */
	virtual int default_cell(int row, int col) const { return 0; }
	/** Text of a slot until the host sets one (also used by the preview). */
	virtual const char* default_text(int slot) const { return ""; }
};

/** A plugin's editor: its parameters and skin (see RVX_EDITOR_SPEC). */
struct editor_spec_t {
	const char* name; ///< e.g. "fuzz"
	const param_desc_t* params;
	int num_params; ///< at most max_params
	const skin_t& skin;
};

/** Colours of the classic panel (rvx::ui::widgets::classic_skin_t). */
struct theme_t {
	rgb_t bg_top;	  ///< background gradient, top
	rgb_t bg_bottom;  ///< background gradient, bottom
	rgb_t panel;	  ///< knob body / inset panels
	rgb_t accent;	  ///< value arcs, wordmark
	rgb_t accent_dim; ///< arc tracks, outlines
	rgb_t text;		  ///< labels
	rgb_t text_dim;	  ///< subtitle, value readouts
};

/** Teal/mint on deep navy, the classic panel of Crush. */
extern const theme_t theme_teal;

/** Windowing system the editor uses on this build. */
enum class platform_t { cocoa, win32, x11 };

/** The native platform of this build. */
platform_t native_platform();

class editor_t {
public:
	editor_t(const editor_spec_t& spec, listener_t& listener);
	~editor_t();
	editor_t(const editor_t&) = delete;
	editor_t& operator=(const editor_t&) = delete;

	/** The skin's size in logical pixels. */
	int width() const;
	int height() const;

	/** Creates the child view inside `parent`. False on failure. */
	bool attach(void* parent);
	/** Destroys the child view (releasing held keys); safe when not attached.
	 */
	void detach();
	bool attached() const;

	/** Host-side parameter change (automation, preset load). */
	void set_param(int index, float normalized);
	float param(int index) const;

	/** Host-side grid cell change; repaints when it differs. */
	void set_cell(int row, int col, int value);
	int cell(int row, int col) const;
	/** Host-side text (truncated to max_text_len - 1 bytes). */
	void set_text(int slot, const char* text);

	/** The native child view (NSView*, HWND, X11 Window), or nullptr. */
	void* native_handle() const;

	/**
	 * Periodic tick from the host's UI thread (VST2 effEditIdle, VST3 timer,
	 * CLAP timer-support). Pumps X11 events; elsewhere it only repaints when
	 * something changed. Cheap to call often.
	 */
	void idle();

	/** X11 connection fd for CLAP posix-fd-support / VST3 IRunLoop, else -1. */
	int fd() const;

	struct impl_t;

private:
	impl_t* m;
};

} // namespace rvx::ui

/**
 * Defines `const rvx::ui::editor_spec_t& rvx_editor_spec_<name>()` in a
 * plugin's skin.cpp; the plugin glue and the preview tool call it.
 */
#define RVX_EDITOR_SPEC(name, params, num_params, skin)                        \
	const rvx::ui::editor_spec_t& rvx_editor_spec_##name() {                   \
		static const rvx::ui::editor_spec_t spec{ #name, params, num_params,   \
			skin };                                                            \
		return spec;                                                           \
	}
/** Declares the function RVX_EDITOR_SPEC defines. */
#define RVX_DECLARE_EDITOR_SPEC(name)                                          \
	const rvx::ui::editor_spec_t& rvx_editor_spec_##name()
