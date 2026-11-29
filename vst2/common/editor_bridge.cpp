/**
 * @file editor_bridge.cpp
 * @brief AEffEditor implementation that hosts an rvx::ui::editor_t.
 */
#include "rvx_vst2.h"

namespace rvx::vst2 {

/** @brief Builds the editor and its fixed rectangle. */
editor_bridge_t::editor_bridge_t(
	AudioEffectX* fx, const rvx::ui::editor_spec_t& spec)
	: AEffEditor(fx), fx_(fx), editor_(spec, *this) {
	rect_.top = 0;
	rect_.left = 0;
	rect_.bottom = (short)editor_.height();
	rect_.right = (short)editor_.width();
}

editor_bridge_t::~editor_bridge_t() { editor_.detach(); }

/** @brief Reports the editor size to the host. */
bool editor_bridge_t::getRect(ERect** rect) {
	*rect = &rect_;
	return true;
}

/** @brief Attaches the editor to the host's parent window. */
bool editor_bridge_t::open(void* ptr) {
	AEffEditor::open(ptr);
	if (!editor_.attach(ptr)) {
		systemWindow = nullptr;
		return false;
	}
	return true;
}

/** @brief Detaches the editor from the parent window. */
void editor_bridge_t::close() {
	editor_.detach();
	AEffEditor::close();
}

/** @brief Periodic UI tick. */
void editor_bridge_t::idle() { editor_.idle(); }

/** @brief Updates the knob for a host-side change. */
void editor_bridge_t::sync(int index, float normalized) {
	if (editor_.attached()) editor_.set_param(index, normalized);
}

void editor_bridge_t::begin_edit(int index) { fx_->beginEdit(index); }

void editor_bridge_t::perform_edit(int index, float normalized) {
	fx_->setParameterAutomated(index, normalized);
}

void editor_bridge_t::end_edit(int index) { fx_->endEdit(index); }

} // namespace rvx::vst2
