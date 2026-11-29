/**
 * @file controller.cpp
 * @brief Shared EditController base and exponential parameter type.
 */
#include "rvx/vst3.h"

#include "pluginterfaces/vst/ivstplugview.h"

#include <algorithm>
#include <cstring>

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace rvx::vst3 {

log_param_t::log_param_t(const TChar* title, ParamID id, const TChar* units,
	double min_plain, double max_plain, double default_plain, UnitID unit)
	: RangeParameter(title, id, units, min_plain, max_plain, default_plain, 0,
		  ParameterInfo::kCanAutomate, unit) {
	info.defaultNormalizedValue = valueNormalized = toNormalized(default_plain);
	precision = 0;
}

ParamValue log_param_t::toPlain(ParamValue normalized) const {
	return log_plain(normalized, getMin(), getMax());
}

ParamValue log_param_t::toNormalized(ParamValue plain) const {
	if (plain <= getMin()) return 0.;
	if (plain >= getMax()) return 1.;
	return std::log(plain / getMin()) / std::log(getMax() / getMin());
}

controller_base_t::~controller_base_t() = default;

void controller_base_t::remove_view(editor_view_t* v) {
	views.erase(std::remove(views.begin(), views.end(), v), views.end());
}

IPlugView* PLUGIN_API controller_base_t::createView(FIDString name) {
	if (name && std::strcmp(name, ViewType::kEditor) == 0)
		return new editor_view_t(this, editor_spec());
	return nullptr;
}

tresult PLUGIN_API controller_base_t::getParamStringByValue(
	ParamID tag, ParamValue value, String128 string) {
	const rvx::ui::editor_spec_t& spec = editor_spec();
	if (tag < (ParamID)spec.num_params && spec.params[tag].format) {
		char text[128] = {};
		spec.params[tag].format((float)value, text, sizeof(text));
		std::size_t n = 0;
		for (; n < 127 && text[n]; ++n)
			string[n] = (TChar)(unsigned char)text[n];
		string[n] = 0;
		return kResultTrue;
	}
	return EditControllerEx1::getParamStringByValue(tag, value, string);
}

tresult PLUGIN_API controller_base_t::setParamNormalized(
	ParamID tag, ParamValue value) {
	tresult r = EditControllerEx1::setParamNormalized(tag, value);
	for (editor_view_t* v : views)
		v->set_param((int)tag, (float)value);
	return r;
}

} // namespace rvx::vst3
