/**
 * @file thump_ports.h
 * @brief Thump's port indices (as in thump.ttl), control ranges, drums,
 * pattern and URIs. SDK-free: the DSP, the UI and the skin share it.
 *
 * Thump and Thump Mono have the same ports up to the outputs: the stereo one
 * has out_l and out_r, the mono one only out (index p_out_l), so the one UI
 * works for both.
 */
#pragma once

#include "rvx/lv2_range.h"

#include <cstdint>

namespace rvx::thump {

#define THUMP_URI "https://github.com/321Proteus/reverb-examples/lv2/thump"
#define THUMP_MONO_URI THUMP_URI "-mono"
#define THUMP_UI_URI THUMP_URI "#ui"
#define THUMP__pattern THUMP_URI "#pattern"
#define THUMP__patternName THUMP_URI "#patternName"

/** lv2:index of every port; keep in step with thump.ttl. */
enum port_t : std::uint32_t {
	p_control, ///< atom in: midi:MidiEvent, time:Position, patch:Message
	p_notify,  ///< atom out: patch:Message
	// Control inputs; the editor's parameters 0..5, in this order
	p_kit,
	p_tune,
	p_decay,
	p_swing,
	p_sequencer, ///< play the pattern while the host transport rolls
	p_level,
	// Control output, the editor's parameter 6
	p_step,	 ///< the step playing, -1 when stopped
	p_out_l, ///< "out" of Thump Mono
	p_out_r, ///< Thump (stereo) only
	p_count
};

constexpr std::uint32_t first_editor_port = p_kit;
constexpr int num_editor_params = p_step - p_kit + 1;

using lv2::range_t;
using lv2::scale_t;

/** Ranges of the editor's ports, as in thump.ttl. */
inline constexpr range_t ranges[num_editor_params] = {
	{ 0.f, 2.f, 0.f, scale_t::enumeration }, // kit
	{ -12.f, 12.f, 0.f, scale_t::integer },	 // tune, semitones
	{ 0.25f, 2.f, 1.f, scale_t::log },		 // decay, x
	{ 0.f, 60.f, 20.f },					 // swing, %
	{ 0.f, 1.f, 1.f, scale_t::toggle },		 // sequencer
	{ -24.f, 6.f, -6.f },					 // level, dB
	{ -1.f, 15.f, -1.f, scale_t::integer },	 // step
};

inline constexpr const char* kit_names[3] = { "ANALOG", "CRUNCH", "METAL" };

/** The drums, also the pattern's rows. */
enum drum_t : int { d_kick, d_snare, d_clap, d_hat, num_drums };
inline constexpr const char* drum_names[num_drums] = { "KICK", "SNARE", "CLAP",
	"HAT" };
/** General MIDI notes that play each drum (two per drum). */
inline constexpr int drum_notes[num_drums][2] = { { 36, 35 }, { 38, 40 },
	{ 39, 37 }, { 42, 44 } };

constexpr int num_steps = 16;
/** One cell per drum and step: 0 off, 1 hit, 2 accent. */
using pattern_t = std::uint8_t[num_drums][num_steps];

/** The pattern a new instance starts with. */
inline constexpr std::uint8_t default_pattern[num_drums][num_steps] = {
	{ 2, 0, 0, 0, 1, 0, 0, 0, 2, 0, 0, 1, 1, 0, 0, 0 },
	{ 0, 0, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 2, 0, 0, 1 },
	{ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0 },
	{ 1, 0, 2, 0, 1, 0, 2, 0, 1, 0, 2, 0, 1, 0, 2, 1 },
};
inline constexpr const char* default_pattern_name = "Basic Beat";
/** The name a pattern gets once it is edited. */
inline constexpr const char* edited_pattern_name = "User Pattern";

} // namespace rvx::thump
