#pragma once
// The core's audio backends (audio.h): null (null_audio.cpp) and simulated (simulated_audio.cpp),
// and the per-frame settings sync the engine runs before services().update.
#include <dangine/audio.h>

#include <memory>

namespace dangine {

std::unique_ptr<AudioService> makeSimulatedAudio();
// snd_backend and the bus volume cvars, applied when they change (the engine loop, each frame).
void syncAudioSettings();

} // namespace dangine
