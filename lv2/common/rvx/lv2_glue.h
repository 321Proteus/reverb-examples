/**
 * @file lv2_glue.h
 * @brief Small header-only helpers shared by the LV2 examples: feature
 * lookup and the options the host passes (options:options).
 *
 * Each plugin keeps its own LV2_Descriptor, callbacks and extension tables,
 * so the binaries stay easy to analyse.
 */
#pragma once

#include <lv2/atom/atom.h>
#include <lv2/buf-size/buf-size.h>
#include <lv2/core/lv2.h>
#include <lv2/options/options.h>
#include <lv2/parameters/parameters.h>
#include <lv2/urid/urid.h>

#include <cstdint>
#include <cstring>

namespace rvx::lv2 {

/** The data of feature `uri`, or nullptr when the host doesn't give it. */
inline void* find_feature(const LV2_Feature* const* features, const char* uri) {
	for (; features && *features; ++features)
		if (std::strcmp((*features)->URI, uri) == 0) return (*features)->data;
	return nullptr;
}

/** True when the host lists feature `uri` (data may be null). */
inline bool has_feature(const LV2_Feature* const* features, const char* uri) {
	for (; features && *features; ++features)
		if (std::strcmp((*features)->URI, uri) == 0) return true;
	return false;
}

/** Numeric atom types an option value can come in. */
struct number_types_t {
	LV2_URID atom_int, atom_long, atom_float, atom_double;

	void map(LV2_URID_Map* m) {
		atom_int = m->map(m->handle, LV2_ATOM__Int);
		atom_long = m->map(m->handle, LV2_ATOM__Long);
		atom_float = m->map(m->handle, LV2_ATOM__Float);
		atom_double = m->map(m->handle, LV2_ATOM__Double);
	}

	/** Reads a number of any of the types; false for anything else. */
	bool read(
		LV2_URID type, std::uint32_t size, const void* v, double* out) const {
		if (type == atom_int && size == 4) *out = *(const std::int32_t*)v;
		else if (type == atom_long && size == 8)
			*out = double(*(const std::int64_t*)v);
		else if (type == atom_float && size == 4)
			*out = *(const float*)v;
		else if (type == atom_double && size == 8)
			*out = *(const double*)v;
		else
			return false;
		return true;
	}
};

/** The instance options this example cares about. */
struct host_options_t {
	double sample_rate = 0;		 ///< parameters:sampleRate, 0 if not given
	std::int64_t max_block = -1; ///< buf-size:maxBlockLength, -1 if not given
	std::int64_t nominal_block = -1; ///< buf-size:nominalBlockLength

	/** Reads the options array of the options:options feature. */
	void read(const LV2_Options_Option* opts, LV2_URID_Map* m,
		const number_types_t& types) {
		if (!opts) return;
		const LV2_URID rate = m->map(m->handle, LV2_PARAMETERS__sampleRate);
		const LV2_URID max = m->map(m->handle, LV2_BUF_SIZE__maxBlockLength);
		const LV2_URID nominal =
			m->map(m->handle, LV2_BUF_SIZE__nominalBlockLength);
		for (const LV2_Options_Option* o = opts; o->key || o->value; ++o) {
			double v;
			if (!types.read(o->type, o->size, o->value, &v)) continue;
			if (o->key == rate) sample_rate = v;
			else if (o->key == max)
				max_block = std::int64_t(v);
			else if (o->key == nominal)
				nominal_block = std::int64_t(v);
		}
	}
};

} // namespace rvx::lv2
