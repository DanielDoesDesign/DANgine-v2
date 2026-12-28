// The null audio backend (audio.h): plays nothing and keeps nothing playing. It is what get() falls
// back to when no other backend starts, and the snd_backend "null".
#include "audio/audio_backends.h"

namespace dangine {

namespace {
class NullAudio final : public AudioService {
public:
    VoiceId play(std::string_view, const PlayParams&) override { return 0; }
    void stop(VoiceId) override {}
    void stopAll() override {}
    void setPaused(VoiceId, bool) override {}
    void setVolume(VoiceId, float) override {}
    void setPitch(VoiceId, float) override {}
    void setPosition(VoiceId, const glm::vec3&) override {}
    std::vector<VoiceInfo> voices() const override { return {}; }
    void playMusic(std::string_view, float, bool) override {}
    void stopMusic(float) override {}
    void pauseMusic(bool) override {}
    void seekMusic(float) override {}
    MusicState music() const override { return {}; }
};
} // namespace

std::unique_ptr<AudioService> AudioService::makeNull() { return std::make_unique<NullAudio>(); }

} // namespace dangine
