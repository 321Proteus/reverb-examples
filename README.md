# reverb-examples

Example plugins to explore the functionality of the
[REverb](https://github.com/321Proteus/reverb) plugin toolkit.

There is one effect and one instrument per plugin format. Each is small,
written straight against its SDK, and built for macOS (universal
x86_64 + arm64), Windows x64 and Linux x86_64. That gives a total 18 known binaries to work on.

| Format | Effect | Instrument |
|---|---|---|
| VST2 | **Fuzz**: asymmetric tanh fuzz with tone filter and a footswitch<br>Drive, Tone, Level, Active | **Buzz**: 8-voice noise instrument, white/pink/brown noise into a key-tracked LP/BP/HP filter<br>Noise, Filter, Cutoff, Res, Track, Release |
| VST3 | **Crush**: bitcrusher with sample-rate reducer<br>Bits, Downsample, Mix | **Brush**: 8-voice sine/square/saw pad you can play from its on-screen keyboard<br>Wave, Tone, Attack, Release |
| CLAP | **Tremble**: tremolo, sine to square<br>Rate, Depth, Shape | **Treble**: 8-voice 2-operator FM bell<br>Ratio, Index, Decay |

Each plugin has its own simple editor.

| | |
|---|---|
| ![Fuzz](assets/fuzz.png) | ![Buzz](assets/buzz.png) |
| ![Crush](assets/crush.png) | ![Brush](assets/brush.png) |
| ![Tremble](assets/tremble.png) | ![Treble](assets/treble.png) |

## What each example exercises

- **VST2** (Fuzz, Buzz)
  - Built on the SDK's `AudioEffectX` classes, so the `AEffect` is created in
    the SDK constructor and the plugin class is found through RTTI.
  - Exports `VSTPluginMain`, plus `main_macho` on macOS and a `main` alias on
    Windows.
  - Dispatcher: name, vendor and product strings, category, vendor version and
    `canDo` strings.
  - Flags: HasEditor, CanReplacing, CanDoubleReplacing and ProgramChunks
    (state as a chunk), plus IsSynth and MIDI events for Buzz.
  - Discrete parameters (Buzz's Noise and Filter, Fuzz's Active) show their
    option names to the host.
- **VST3** (Crush, Brush)
  - Each plugin has a separate processor and controller, so every factory
    registers two classes through `BEGIN_FACTORY_DEF` / `DEF_CLASS2`.
  - Processor state is mirrored into the controller.
  - `IPlugView` for NSView, HWND and X11, with `IRunLoop` on Linux.
  - Brush has an event input bus, a `StringListParameter` (Wave), and an
    on-screen keyboard whose notes go from the controller to the processor
    as `IMessage`s ("rvx.note") over `IConnectionPoint`.
- **CLAP** (Tremble, Treble)
  - Plain C++ against the headers.
  - A file-backed `clap_entry` and a `strcmp`-based `get_factory`.
  - One static descriptor with its features.
  - Extensions: `audio-ports`, `params`, `state`, `latency` (Tremble),
    `note-ports` (Treble), `gui`, `timer-support`, and `posix-fd-support` on
    Linux.

All six share one GUI library (`common/ui`). A small software renderer
(shapes, textures, a pixel font and a stroked line font) draws into a pixel
buffer, and a thin backend per OS (Cocoa, Win32, X11) shows it in the host's
window. Each plugin brings its own skin (`<format>/<name>/skin.cpp`): its
size, its controls (knobs, selectors, toggles, a keyboard) and how it draws.
The editor does the mouse handling. Crush keeps the original "classic"
panel, available as `widgets::classic_skin_t`.

## Building

The SDKs are not included. Point `RVX_SDK_ROOT` at a directory holding
`vstsdk2.4/`, `vst3sdk/` (3.6.8 - the `cmake/` and `vstgui4/` submodules are
not needed) and `clap/` (1.2.x). The default is `~/Downloads/rv_sdks`.

| Platform | Command | Needs |
|---|---|---|
| macOS | `tools/build-mac.sh` | Xcode Command Line Tools, CMake 3.25+, Ninja |
| Windows (cross) | `tools/build-win.sh` | LLVM (`clang-cl`, `lld-link`, `llvm-rc`) and an [xwin](https://github.com/Jake-Shadle/xwin) splat in `~/xwin` (`XWIN_DIR`) |
| Linux (Docker) | `tools/build-linux.sh` | Docker. The image extends REverb's `tools/tilgen/Dockerfile` (Debian 12, GCC 12, X11 headers) and is found through `REVERB_DIR` (default `~/Desktop/reverb`) |

Plugins land in `build/<platform>/out/<format>/`.
Stripped copies go to `build/<platform>/stripped/` (turn off with
`-DRVX_STRIPPED_COPIES=OFF`). The normal builds keep their symbols, which IDA
shows instead of REverb's own labels (`vst2_dispatcher`,
`vst3_createInstance_Crush`, `clap_plugin__process`, ...). Open the stripped
copies to see REverb's naming.

`RVX_BUILD=<dir>` and `RVX_TARGETS="rvx_fuzz rvx_buzz"` select the build
directory and the targets for each script.

`tools/package.sh <version>` builds all three platforms and writes the
release archives to `dist/<version>/`: one zip per platform (`with-symbols/`
and `stripped/` for macOS and Linux, one set for Windows) plus `SHA256SUMS`.
The macOS bundles are ad-hoc signed only, so a downloaded copy needs
`xattr -dr com.apple.quarantine <plugin>` before a host will load it.

## Testing

`tools/smoke-test.sh mac` and `tools/smoke-test.sh linux` load each plugin in
REverb's minihost. The minihost processes 200 blocks of a test signal (notes
for the instruments) and unloads the plugin. On Linux the minihost is
compiled in the container from `$REVERB_DIR/src`. The editors are not opened.

To see the static analysis, open a binary from `out/` or `stripped/` in IDA
with REverb installed. For mac arm64, open the slice
(`lipo -thin arm64 Fuzz.vst/Contents/MacOS/Fuzz -output Fuzz-arm64`).

## Layout

```
cmake/                 rvx_add_plugin(), Info.plist template, xwin toolchain
common/ui/             shared editor: canvas, fonts, widgets, Cocoa/Win32/X11 views
common/dsp/            small DSP helpers
vst2/  vst3/  clap/    the plugins (DSP + skin.cpp), with their format glue in <format>/common
docker/  tools/        Linux image, build and smoke-test scripts
assets/                editor screenshots (rvx_ui_preview)
```

The `assets/` images come from `build/mac/rvx_ui_preview <dir>`, which
renders every skin offscreen at 2x (re-compressed afterwards with
`sips -s format png`, since the tool writes uncompressed PNGs).

Code style follows REverb: `.clang-format` v23,
`.clangd` reading `build/mac/compile_commands.json` and Doxygen comments.

## There's more
Here are the programs I used as samples throughout the development process of REverb:
  - [FreePiano](https://freepiano.tiwb.com/en/)
  - [Neural Amp Modeler Gateway](https://github.com/sdatkinson/NeuralAmpModelerPlugin)
  - [sfizz](https://sfztools.github.io/sfizz/)
  - [Wolf Shaper](https://wolf-plugins.github.io/wolf-shaper/)
  - [OctaSine](https://www.octasine.com/)
  - [Cardinal](https://cardinal.kx.studio/)
  - [amsynth](https://github.com/amsynth/amsynth)

This list will probably expand.
## License

Copyright (C) 2026 Proteus

This program is free software: you can redistribute it and/or modify it under
the terms of the GNU General Public License as published by the Free Software
Foundation, either version 3 of the License, or (at your option) any later version. See [LICENSE](LICENSE).

The plugin SDKs are not part of this repository and keep their own licenses. The VST3 examples are built from the VST3 SDK 3.6.8, which is used here under
its GPLv3 option. VST is a registered trademark of Steinberg Media Technologies GmbH.
