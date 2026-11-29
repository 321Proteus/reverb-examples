/**
 * @file entry.cpp
 * @brief VST2 module entry points (VSTPluginMain, and main_macho on macOS).
 */
#include "audioeffect.h"

#if defined(_WIN32)
#define RVX_VST2_EXPORT extern "C" __declspec(dllexport)
#else
#define RVX_VST2_EXPORT extern "C" __attribute__((visibility("default")))
#endif

/** @brief Provided by each plugin. */
AudioEffect* createEffectInstance(audioMasterCallback audioMaster);

/** @brief Standard VST2 entry: checks the host version and builds the effect.
 */
RVX_VST2_EXPORT AEffect* VSTPluginMain(audioMasterCallback audioMaster) {
	if (!audioMaster(0, audioMasterVersion, 0, 0, 0, 0)) return 0;
	AudioEffect* effect = createEffectInstance(audioMaster);
	if (!effect) return 0;
	return effect->getAeffect();
}

#if defined(__APPLE__)
/** @brief Legacy Mach-O entry used by old hosts. */
RVX_VST2_EXPORT AEffect* main_macho(audioMasterCallback audioMaster) {
	return VSTPluginMain(audioMaster);
}
#endif
