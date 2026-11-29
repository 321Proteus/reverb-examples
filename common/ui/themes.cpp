/**
 * @file themes.cpp
 * @brief The three colour themes shared by the example plugin pairs.
 */
#include "rvx/ui.h"

namespace rvx::ui {
const theme_t theme_amber{ 0x2b2724, 0x131110, 0x3b352f, 0xffb02e, 0x7a5424,
	0xf4e8d8, 0xa09282 };
const theme_t theme_teal{ 0x12294a, 0x070f1c, 0x1b3858, 0x40f0c8, 0x23675f,
	0xe2f6f3, 0x82abb0 };
const theme_t theme_magenta{ 0x231229, 0x09060b, 0x2e1a36, 0xff4fd8, 0x69307c,
	0xf8e8fc, 0xa48cad };
} // namespace rvx::ui
