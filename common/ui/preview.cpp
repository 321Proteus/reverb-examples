/**
 * @file preview.cpp
 * @brief Offscreen preview tool: renders every example plugin's editor at 2x
 * into binary PPM files (usage: rvx_ui_preview <output-dir>).
 */
#include "panel.h"

#include <cstdio>
#include <string>

using namespace rvx::ui;

namespace {

struct sample_listener_t : listener_t {
	void begin_edit(int) override {}
	void perform_edit(int, float) override {}
	void end_edit(int) override {}
	void format_value(int i, float v, char* out, std::size_t n) override {
		static const char* const units[] = { "%.1f dB", "%.0f Hz", "%.0f %%",
			"%.2f ms" };
		const float scaled[] = { v * 24.f - 12.f, 20.f + v * 19980.f, v * 100.f,
			v * 500.f };
		std::snprintf(out, n, units[i & 3], static_cast<double>(scaled[i & 3]));
	}
};

struct sample_t {
	const char* title;
	const char* subtitle;
	const theme_t* theme;
	const char* labels[3];
};

} // namespace

int main(int argc, char** argv) {
	if (argc < 2) {
		std::fprintf(stderr, "usage: %s <output-dir>\n", argv[0]);
		return 1;
	}
	const sample_t samples[] = {
		{ "FUZZ", "VST2 EFFECT", &theme_amber, { "DRIVE", "TONE", "LEVEL" } },
		{ "BUZZ", "VST2 INSTRUMENT", &theme_amber,
			{ "PULSE", "RELEASE", "LEVEL" } },
		{ "CRUSH", "VST3 EFFECT", &theme_teal, { "BITS", "RATE", "MIX" } },
		{ "BRUSH", "VST3 INSTRUMENT", &theme_teal,
			{ "COLOR", "ATTACK", "RELEASE" } },
		{ "TREMBLE", "CLAP EFFECT", &theme_magenta,
			{ "RATE", "DEPTH", "SHAPE" } },
		{ "TREBLE", "CLAP INSTRUMENT", &theme_magenta,
			{ "RATIO", "INDEX", "DECAY" } },
	};
	const float values[] = { 0.25f, 0.6f, 0.9f };
	sample_listener_t l;
	for (const sample_t& s : samples) {
		editor_desc_t d{ s.title, s.subtitle, *s.theme, 3, s.labels, values };
		detail::canvas_t c(editor_t::width * 2, editor_t::height * 2);
		detail::render_panel(c, 2, d, values, 1, -1, l);
		const std::string path = std::string(argv[1]) + "/" + s.title + ".ppm";
		std::FILE* f = std::fopen(path.c_str(), "wb");
		if (!f) {
			std::perror(path.c_str());
			return 1;
		}
		std::fprintf(f, "P6\n%d %d\n255\n", c.width(), c.height());
		for (int i = 0; i < c.width() * c.height(); ++i) {
			const std::uint32_t p = c.data()[i];
			const unsigned char rgb[3] = { static_cast<unsigned char>(p >> 16),
				static_cast<unsigned char>(p >> 8),
				static_cast<unsigned char>(p) };
			std::fwrite(rgb, 1, 3, f);
		}
		std::fclose(f);
	}
	return 0;
}
