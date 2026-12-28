// The simulated audio backend (audio.h): silent, but voices and music run on a clock as a real
// backend's would (a sound's length from its file, WAV headers; 1 s when unknown), so the studio's
// player and the tests see them play, loop, fade and end. The default until a real backend exists.
#include "audio/audio_backends.h"

#include <algorithm>

namespace dangine {

namespace {
constexpr float kUnknownLength = 1.0f; // seconds, for files whose length is not known (MP3 and the like)

class SimulatedAudio final : public AudioService {
public:
    VoiceId play(std::string_view sound, const PlayParams& params) override {
        const AudioAsset* a = findAudioAsset(sound);
        if (!a) return 0;
        VoiceInfo v;
        v.id = nextId_++;
        if (nextId_ == 0) nextId_ = 1;
        v.sound = a->name, v.params = params, v.length = a->length;
        voices_.push_back(v);
        return v.id;
    }
    void stop(VoiceId id) override {
        std::erase_if(voices_, [id](const VoiceInfo& v) { return v.id == id; });
    }
    void stopAll() override { voices_.clear(); }
    void setPaused(VoiceId id, bool paused) override {
        if (VoiceInfo* v = find(id)) v->paused = paused;
    }
    void setVolume(VoiceId id, float volume) override {
        if (VoiceInfo* v = find(id)) v->params.volume = std::max(0.0f, volume);
    }
    void setPitch(VoiceId id, float pitch) override {
        if (VoiceInfo* v = find(id)) v->params.pitch = std::max(0.01f, pitch);
    }
    void setPosition(VoiceId id, const glm::vec3& position) override {
        if (VoiceInfo* v = find(id)) v->params.position = position;
    }
    std::vector<VoiceInfo> voices() const override { return voices_; }

    void playMusic(std::string_view track, float fadeIn, bool loop) override {
        const AudioAsset* a = findAudioAsset(track);
        if (!a) return;
        music_ = {};
        music_.track = a->name, music_.playing = true, music_.loop = loop, music_.length = a->length;
        fadeRate_ = fadeIn > 0.0f ? 1.0f / fadeIn : 0.0f;
        music_.fade = fadeIn > 0.0f ? 0.0f : 1.0f;
        stopping_ = false;
    }
    void stopMusic(float fadeOut) override {
        if (music_.track.empty()) return;
        if (fadeOut <= 0.0f) return void(music_ = {});
        fadeRate_ = 1.0f / fadeOut, stopping_ = true;
    }
    void pauseMusic(bool paused) override {
        if (!music_.track.empty()) music_.paused = paused;
    }
    void seekMusic(float seconds) override {
        if (music_.track.empty()) return;
        const float length = music_.length > 0.0f ? music_.length : kUnknownLength;
        music_.position = std::clamp(seconds, 0.0f, length);
    }
    MusicState music() const override { return music_; }

    void update(float dt) override {
        for (VoiceInfo& v : voices_) {
            if (v.paused) continue;
            v.time += dt * v.params.pitch;
            const float length = v.length > 0.0f ? v.length : kUnknownLength;
            if (v.params.loop && v.time >= length) v.time -= length * static_cast<float>(static_cast<int>(v.time / length));
        }
        std::erase_if(voices_, [](const VoiceInfo& v) { return !v.params.loop && v.time >= (v.length > 0.0f ? v.length : kUnknownLength); });
        if (music_.track.empty() || music_.paused) return;
        const float length = music_.length > 0.0f ? music_.length : kUnknownLength;
        music_.position += dt;
        if (music_.position >= length) {
            if (!music_.loop) return void(music_ = {});
            music_.position -= length;
        }
        if (stopping_) {
            music_.fade -= dt * fadeRate_;
            if (music_.fade <= 0.0f) music_ = {}, stopping_ = false;
        } else if (music_.fade < 1.0f) {
            music_.fade = std::min(1.0f, music_.fade + dt * fadeRate_);
        }
    }

private:
    VoiceInfo* find(VoiceId id) {
        for (VoiceInfo& v : voices_)
            if (v.id == id) return &v;
        return nullptr;
    }
    std::vector<VoiceInfo> voices_;
    VoiceId nextId_ = 1;
    MusicState music_;
    float fadeRate_ = 0.0f;
    bool stopping_ = false;
};
} // namespace

std::unique_ptr<AudioService> makeSimulatedAudio() { return std::make_unique<SimulatedAudio>(); }

} // namespace dangine
