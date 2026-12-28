#pragma once
// The core's audio backends (audio.h): null (null_audio.cpp), simulated (simulated_audio.cpp) and
// miniaudio (miniaudio_audio.cpp: the real sound, the default),
// and the per-frame settings sync the engine runs before services().update.
#include <dangine/audio.h>

#include <memory>

namespace dangine {

std::unique_ptr<AudioService> makeSimulatedAudio();
// Sounds on miniaudio's own audio thread; files load on its resource manager's thread (effects decoded
// once and cached, music streamed). With no audio device it does not start and the service falls back.
std::unique_ptr<AudioService> makeMiniaudioAudio();
// snd_backend and the bus volume cvars, applied when they change (the engine loop, each frame).
void syncAudioSettings();

} // namespace dangine
