/**
 * @file vst3.h
 * @brief Glue shared by the VST3 examples: IPlugView hosting rvx::ui::editor_t,
 * an EditController base that serves that view, and small state/parameter
 * helpers.
 */
#pragma once

#include "rvx/ui.h"

#include "base/source/fobject.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/gui/iplugview.h"
#include "public.sdk/source/vst/vsteditcontroller.h"
#include "public.sdk/source/vst/vstparameters.h"

#include <cmath>
#include <cstdint>
#include <vector>

namespace rvx::vst3 {

class controller_base_t;

/** Parameter with an exponential normalized <-> plain mapping (times, in ms).
 */
class log_param_t : public Steinberg::Vst::RangeParameter {
public:
	/** @brief Builds a continuous parameter spanning [min_plain, max_plain]
	 * exponentially. */
	log_param_t(const Steinberg::Vst::TChar* title, Steinberg::Vst::ParamID id,
		const Steinberg::Vst::TChar* units, double min_plain, double max_plain,
		double default_plain, Steinberg::Vst::UnitID unit);

	/** @brief Normalized to plain value. */
	Steinberg::Vst::ParamValue toPlain(
		Steinberg::Vst::ParamValue normalized) const SMTG_OVERRIDE;
	/** @brief Plain to normalized value. */
	Steinberg::Vst::ParamValue toNormalized(
		Steinberg::Vst::ParamValue plain) const SMTG_OVERRIDE;
};

/** @brief Plain value of an exponential range for a normalized position
 * (processor side). */
inline double log_plain(double normalized, double lo, double hi) {
	return lo * std::pow(hi / lo, normalized);
}

/** @brief Writes a trivially copyable value to a stream; false on a short
 * write. */
template <class T> bool write_pod(Steinberg::IBStream* s, const T& v) {
	Steinberg::int32 n = 0;
	return s &&
		   s->write(const_cast<T*>(&v), (Steinberg::int32)sizeof(T), &n) ==
			   Steinberg::kResultOk &&
		   n == (Steinberg::int32)sizeof(T);
}

/** @brief Reads a trivially copyable value from a stream; false on a short
 * read. */
template <class T> bool read_pod(Steinberg::IBStream* s, T& v) {
	Steinberg::int32 n = 0;
	return s &&
		   s->read(&v, (Steinberg::int32)sizeof(T), &n) ==
			   Steinberg::kResultOk &&
		   n == (Steinberg::int32)sizeof(T);
}

/** IPlugView showing an editor_t; also the editor's listener towards the
 * controller. */
class editor_view_t : public Steinberg::FObject,
					  public Steinberg::IPlugView,
#if LINUX
					  public Steinberg::Linux::IEventHandler,
					  public Steinberg::Linux::ITimerHandler,
#endif
					  private rvx::ui::listener_t {
public:
	/** @brief Creates a view whose param i drives parameter id i of
	 * `controller`. */
	editor_view_t(
		controller_base_t* controller, const rvx::ui::editor_spec_t& spec);
	~editor_view_t() override;

	/** @brief Host-side parameter change forwarded to the editor. */
	void set_param(int index, float normalized);
	/** @brief Periodic tick (repaint/event pump). */
	void tick();

	// IPlugView
	Steinberg::tresult PLUGIN_API isPlatformTypeSupported(
		Steinberg::FIDString type) SMTG_OVERRIDE;
	Steinberg::tresult PLUGIN_API attached(
		void* parent, Steinberg::FIDString type) SMTG_OVERRIDE;
	Steinberg::tresult PLUGIN_API removed() SMTG_OVERRIDE;
	Steinberg::tresult PLUGIN_API onWheel(float) SMTG_OVERRIDE {
		return Steinberg::kResultFalse;
	}
	Steinberg::tresult PLUGIN_API onKeyDown(
		Steinberg::char16, Steinberg::int16, Steinberg::int16) SMTG_OVERRIDE {
		return Steinberg::kResultFalse;
	}
	Steinberg::tresult PLUGIN_API onKeyUp(
		Steinberg::char16, Steinberg::int16, Steinberg::int16) SMTG_OVERRIDE {
		return Steinberg::kResultFalse;
	}
	Steinberg::tresult PLUGIN_API getSize(
		Steinberg::ViewRect* size) SMTG_OVERRIDE;
	Steinberg::tresult PLUGIN_API onSize(
		Steinberg::ViewRect* new_size) SMTG_OVERRIDE;
	Steinberg::tresult PLUGIN_API onFocus(Steinberg::TBool) SMTG_OVERRIDE {
		return Steinberg::kResultFalse;
	}
	Steinberg::tresult PLUGIN_API setFrame(
		Steinberg::IPlugFrame* frame) SMTG_OVERRIDE;
	Steinberg::tresult PLUGIN_API canResize() SMTG_OVERRIDE {
		return Steinberg::kResultFalse;
	}
	Steinberg::tresult PLUGIN_API checkSizeConstraint(
		Steinberg::ViewRect* rect) SMTG_OVERRIDE;

#if LINUX
	void PLUGIN_API onFDIsSet(Steinberg::Linux::FileDescriptor) SMTG_OVERRIDE {
		tick();
	}
	void PLUGIN_API onTimer() SMTG_OVERRIDE { tick(); }
#endif

	OBJ_METHODS(editor_view_t, Steinberg::FObject)
	DEFINE_INTERFACES
	DEF_INTERFACE(Steinberg::IPlugView)
#if LINUX
	DEF_INTERFACE(Steinberg::Linux::IEventHandler)
	DEF_INTERFACE(Steinberg::Linux::ITimerHandler)
#endif
	END_DEFINE_INTERFACES(Steinberg::FObject)
	REFCOUNT_METHODS(Steinberg::FObject)

private:
	// rvx::ui::listener_t
	void begin_edit(int index) override;
	void perform_edit(int index, float normalized) override;
	void end_edit(int index) override;
	void format_value(
		int index, float normalized, char* out, std::size_t size) override;
	void note_on(int key, float velocity) override;
	void note_off(int key) override;

	void close();
	void start_timer();
	void stop_timer();

	controller_base_t* controller;
	rvx::ui::editor_t editor;
	int num_params;
	Steinberg::IPtr<Steinberg::IPlugFrame> frame;
	void* timer = nullptr;
};

/** EditControllerEx1 that serves the shared editor and mirrors host changes
 * into it. */
class controller_base_t : public Steinberg::Vst::EditControllerEx1 {
public:
	~controller_base_t() override;

	/** @brief Editor spec of the concrete plugin (from its skin.cpp). */
	virtual const rvx::ui::editor_spec_t& editor_spec() const = 0;
	/** @brief A keyboard control key went down (on) or up (UI thread). */
	virtual void on_note(int key, float velocity, bool on) {}
	/** @brief The editor was closed (release anything it was holding). */
	virtual void on_editor_closed() {}

	/** @brief Value text from the skin's format function when it has one. */
	Steinberg::tresult PLUGIN_API getParamStringByValue(
		Steinberg::Vst::ParamID tag, Steinberg::Vst::ParamValue value,
		Steinberg::Vst::String128 string) SMTG_OVERRIDE;

	Steinberg::IPlugView* PLUGIN_API createView(
		Steinberg::FIDString name) SMTG_OVERRIDE;
	Steinberg::tresult PLUGIN_API setParamNormalized(
		Steinberg::Vst::ParamID tag,
		Steinberg::Vst::ParamValue value) SMTG_OVERRIDE;

	/** @brief Views register while alive so host changes reach them. */
	void add_view(editor_view_t* v) { views.push_back(v); }
	/** @brief Unregisters a view. */
	void remove_view(editor_view_t* v);

private:
	std::vector<editor_view_t*> views;
};

} // namespace rvx::vst3
