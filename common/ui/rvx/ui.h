/**
 * @file ui.h
 * @brief Format-neutral plugin editor: a styled knob panel drawn by a small
 * software renderer and shown in the host's parent window.
 *
 * Every example plugin's GUI is one rvx::ui::editor_t. The format glue (VST2
 * AEffEditor, VST3 IPlugView, CLAP gui extension) only forwards the parent
 * window and the parameter traffic:
 *
 *   host -> plugin   editor.set_param(i, normalized)
 *   plugin <- user   listener_t::begin_edit / perform_edit / end_edit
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

/** Colours of one plugin pair. */
struct theme_t {
	rgb_t bg_top;	  ///< background gradient, top
	rgb_t bg_bottom;  ///< background gradient, bottom
	rgb_t panel;	  ///< knob body / inset panels
	rgb_t accent;	  ///< value arcs, wordmark
	rgb_t accent_dim; ///< arc tracks, outlines
	rgb_t text;		  ///< labels
	rgb_t text_dim;	  ///< subtitle, value readouts
};

/** The three pair themes (defined in themes.cpp). */
extern const theme_t
	theme_amber; ///< VST2 Fuzz/Buzz: amber on charcoal, "vintage pedal"
extern const theme_t theme_teal; ///< VST3 Crush/Brush: teal/mint on deep navy
extern const theme_t
	theme_magenta; ///< CLAP Tremble/Treble: magenta/violet on near-black

/** Receives edits made in the editor. */
struct listener_t {
	virtual ~listener_t() = default;
	virtual void begin_edit(int index) = 0;
	virtual void perform_edit(int index, float normalized) = 0;
	virtual void end_edit(int index) = 0;
	/** Text under the knob, e.g. "12.0 dB". */
	virtual void format_value(
		int index, float normalized, char* out, std::size_t size) = 0;
};

/** What the editor shows. Strings must outlive the editor. */
struct editor_desc_t {
	const char* title;	  ///< wordmark, e.g. "FUZZ"
	const char* subtitle; ///< small caption, e.g. "VST2 EFFECT"
	theme_t theme;
	int num_params;			   ///< 1..4 knobs
	const char* const* labels; ///< num_params knob labels
	const float* defaults;	   ///< num_params initial normalized values
};

/** Windowing system the editor uses on this build. */
enum class platform_t { cocoa, win32, x11 };

/** The native platform of this build. */
platform_t native_platform();

class editor_t {
public:
	static constexpr int width = 480;
	static constexpr int height = 260;

	editor_t(const editor_desc_t& desc, listener_t& listener);
	~editor_t();
	editor_t(const editor_t&) = delete;
	editor_t& operator=(const editor_t&) = delete;

	/** Creates the child view inside `parent`. False on failure. */
	bool attach(void* parent);
	/** Destroys the child view; safe to call when not attached. */
	void detach();
	bool attached() const;

	/** Host-side parameter change (automation, preset load). */
	void set_param(int index, float normalized);
	float param(int index) const;

	/**
	 * Periodic tick from the host's UI thread (VST2 effEditIdle, VST3 IRunLoop
	 * timer, CLAP timer-support). Pumps X11 events; elsewhere it only repaints
	 * when something changed. Cheap to call often.
	 */
	void idle();

	/** X11 connection fd for CLAP posix-fd-support / VST3 IRunLoop, else -1. */
	int fd() const;

	struct impl_t;

private:
	impl_t* m;
};

} // namespace rvx::ui
