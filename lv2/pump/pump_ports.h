/**
 * @file pump_ports.h
 * @brief Pump's port indices (as in pump.ttl), control ranges and URIs.
 * SDK-free: the DSP, the UI and the skin share it.
 */
#pragma once

#include "rvx/lv2_range.h"

#include <cstdint>

namespace rvx::pump {

#define PUMP_URI "https://github.com/321Proteus/reverb-examples/lv2/pump"
#define PUMP_UI_URI PUMP_URI "#ui"
#define PUMP__releaseTime PUMP_URI "#releaseTime"
#define PUMP__tempo PUMP_URI "#tempo"

/** lv2:index of every port; keep in step with pump.ttl. */
enum port_t : std::uint32_t {
	p_in_l,
	p_in_r,
	p_side_l, ///< lv2:isSideChain
	p_side_r, ///< lv2:isSideChain
	p_out_l,
	p_out_r,
	p_control, ///< atom in: time:Position, patch:Message
	p_notify,  ///< atom out: patch:Message
	// Control inputs; the editor's parameters 0..8, in this order
	p_threshold,
	p_ratio,
	p_attack,
	p_release,
	p_sync, ///< release synced to the host tempo
	p_gate,
	p_sidechain, ///< key from the sidechain input
	p_makeup,
	p_lookahead,
	// Control outputs, also shown in the editor (its parameters 9 and 10)
	p_reduction, ///< gain reduction meter, dB
	p_level,	 ///< output level meter, dBFS
	p_latency,	 ///< lv2:latency, frames
	p_envelope,	 ///< CV out: the gain the compressor and gate apply
	p_count
};

/** The editor's parameters: p_threshold .. p_level. */
constexpr std::uint32_t first_editor_port = p_threshold;
constexpr int num_editor_params = p_level - p_threshold + 1;

using lv2::range_t;
using lv2::scale_t;

/** Ranges of the editor's ports, as in pump.ttl. */
inline constexpr range_t ranges[num_editor_params] = {
	{ -60.f, 0.f, -20.f },					 // threshold, dB
	{ 1.f, 20.f, 4.f, scale_t::log },		 // ratio
	{ 0.1f, 100.f, 5.f, scale_t::log },		 // attack, ms
	{ 10.f, 2000.f, 150.f, scale_t::log },	 // release, ms
	{ 0.f, 4.f, 0.f, scale_t::enumeration }, // sync
	{ -90.f, -20.f, -70.f },				 // gate, dB (-90: open)
	{ 0.f, 1.f, 0.f, scale_t::toggle },		 // sidechain
	{ 0.f, 24.f, 0.f },						 // makeup, dB
	{ 0.f, 5.f, 2.f, scale_t::integer },	 // lookahead, ms
	{ 0.f, 24.f, 0.f },						 // reduction, dB
	{ -60.f, 6.f, -60.f },					 // level, dBFS
};

/** Release sync options; beats of each, 0 for "free". */
inline constexpr const char* sync_names[5] = { "FREE", "1/16", "1/8", "1/4",
	"1/2" };
inline constexpr float sync_beats[5] = { 0.f, 0.25f, 0.5f, 1.f, 2.f };

} // namespace rvx::pump
