// The miniaudio backend (miniaudio_audio.h): an ma_engine (device, mixer, spatialisation), a sound
// group per bus (Music, SFX, UI; the master is the engine's own volume), a sound per voice, and one
// streamed sound for the music. Fades are this file's, a volume ramp each frame, as the simulated
// backend's are, so the tools read the same state from both.
#include <dangine/miniaudio/miniaudio_audio.h>

#include <dangine/app.h>
#include <dangine/audio.h>
#include <dangine/cvar.h>
#include <dangine/log.h>

#include <miniaudio.h>

#include <algorithm>
#include <limits>
#include <array>
#include <memory>
#include <string>
#include <vector>

namespace dangine {

namespace {

class MiniaudioAudio final : public AudioService {
public:
    ~MiniaudioAudio() override { stop(); }

    bool start() override {
        engine_ = std::make_unique<ma_engine>();
        ma_engine_config config = ma_engine_config_init();
        if (ma_engine_init(&config, engine_.get()) != MA_SUCCESS) {
            log::warn("audio: miniaudio could not open an audio device");
            engine_.reset();
            return false;
        }
        for (int i = 1; i < kBusCount; ++i) { // Music, SFX, UI (the master is the engine's volume)
            groups_[i] = std::make_unique<ma_sound_group>();
            if (ma_sound_group_init(engine_.get(), 0, nullptr, groups_[i].get()) != MA_SUCCESS) groups_[i].reset();
        }
        for (int i = 0; i < kBusCount; ++i) busChanged(static_cast<Bus>(i));
        listenerChanged();
        log::info("audio: miniaudio on {} Hz", ma_engine_get_sample_rate(engine_.get()));
        return true;
    }

    void stop() override {
        if (!engine_) return;
        voices_.clear();
        music_.reset();
        for (auto& g : groups_)
            if (g) ma_sound_group_uninit(g.get()), g.reset();
        ma_engine_uninit(engine_.get());
        engine_.reset();
    }

    // ---- Sounds ----

    VoiceId play(std::string_view sound, const PlayParams& params) override {
        const AudioAsset* a = engine_ ? findAudioAsset(sound) : nullptr;
        if (!a) return 0;
        // Decoded once (the resource manager keeps it for the next play), on its own thread.
        ma_uint32 flags = MA_SOUND_FLAG_DECODE | MA_SOUND_FLAG_ASYNC;
        if (!params.position) flags |= MA_SOUND_FLAG_NO_SPATIALIZATION;
        auto s = std::make_unique<Sound>();
        if (ma_sound_init_from_file(engine_.get(), a->path.c_str(), flags, group(params.bus), nullptr, &s->sound) != MA_SUCCESS) {
            log::warn("audio: miniaudio could not play {}", a->name);
            return 0;
        }
        s->ready = true;
        Voice v;
        v.info.id = nextId_++;
        if (nextId_ == 0) nextId_ = 1;
        v.info.sound = a->name, v.info.params = params, v.info.length = a->length;
        v.sound = std::move(s);
        ma_sound* m = &v.sound->sound;
        ma_sound_set_volume(m, std::max(0.0f, params.volume));
        ma_sound_set_pitch(m, std::max(0.01f, params.pitch));
        ma_sound_set_looping(m, params.loop ? MA_TRUE : MA_FALSE);
        if (params.position) place(m, params);
        ma_sound_start(m);
        voices_.push_back(std::move(v));
        return voices_.back().info.id;
    }

    void stop(VoiceId id) override {
        std::erase_if(voices_, [id](const Voice& v) { return v.info.id == id; });
    }
    void stopAll() override { voices_.clear(); }

    void setPaused(VoiceId id, bool paused) override {
        Voice* v = find(id);
        if (!v || v->info.paused == paused) return;
        v->info.paused = paused;
        if (paused) ma_sound_stop(&v->sound->sound); // keeps its place
        else ma_sound_start(&v->sound->sound);
    }
    void setVolume(VoiceId id, float volume) override {
        if (Voice* v = find(id)) v->info.params.volume = std::max(0.0f, volume), ma_sound_set_volume(&v->sound->sound, v->info.params.volume);
    }
    void setPitch(VoiceId id, float pitch) override {
        if (Voice* v = find(id)) v->info.params.pitch = std::max(0.01f, pitch), ma_sound_set_pitch(&v->sound->sound, v->info.params.pitch);
    }
    void setPosition(VoiceId id, const glm::vec3& position) override {
        Voice* v = find(id);
        if (!v) return;
        v->info.params.position = position;
        place(&v->sound->sound, v->info.params);
    }
    std::vector<VoiceInfo> voices() const override {
        std::vector<VoiceInfo> out;
        out.reserve(voices_.size());
        for (const Voice& v : voices_) out.push_back(v.info);
        return out;
    }

    // ---- Music ----

    void playMusic(std::string_view track, float fadeIn, bool loop) override {
        const AudioAsset* a = engine_ ? findAudioAsset(track) : nullptr;
        if (!a) return;
        music_.reset();
        musicState_ = {};
        // Streamed from the file (a page at a time on the resource manager's thread), never decoded whole.
        auto s = std::make_unique<Sound>();
        const ma_uint32 flags = MA_SOUND_FLAG_STREAM | MA_SOUND_FLAG_NO_SPATIALIZATION;
        if (ma_sound_init_from_file(engine_.get(), a->path.c_str(), flags, group(Bus::Music), nullptr, &s->sound) != MA_SUCCESS) {
            log::warn("audio: miniaudio could not play the track {}", a->name);
            return;
        }
        s->ready = true;
        music_ = std::move(s);
        musicState_.track = a->name, musicState_.playing = true, musicState_.loop = loop, musicState_.length = a->length;
        if (musicState_.length <= 0.0f) ma_sound_get_length_in_seconds(&music_->sound, &musicState_.length);
        fadeRate_ = fadeIn > 0.0f ? 1.0f / fadeIn : 0.0f;
        musicState_.fade = fadeIn > 0.0f ? 0.0f : 1.0f;
        stopping_ = false;
        ma_sound_set_looping(&music_->sound, loop ? MA_TRUE : MA_FALSE);
        ma_sound_set_volume(&music_->sound, musicState_.fade);
        ma_sound_start(&music_->sound);
    }
    void stopMusic(float fadeOut) override {
        if (!music_) return;
        if (fadeOut <= 0.0f) return endMusic();
        fadeRate_ = 1.0f / fadeOut, stopping_ = true;
    }
    void pauseMusic(bool paused) override {
        if (!music_ || musicState_.paused == paused) return;
        musicState_.paused = paused;
        if (paused) ma_sound_stop(&music_->sound);
        else ma_sound_start(&music_->sound);
    }
    void seekMusic(float seconds) override {
        if (!music_) return;
        ma_uint32 rate = 0;
        if (ma_sound_get_data_format(&music_->sound, nullptr, nullptr, &rate, nullptr, 0) != MA_SUCCESS || rate == 0) return;
        const float length = musicState_.length > 0.0f ? musicState_.length : seconds;
        const float at = std::clamp(seconds, 0.0f, length);
        ma_sound_seek_to_pcm_frame(&music_->sound, static_cast<ma_uint64>(static_cast<double>(at) * rate));
        musicState_.position = at;
    }
    MusicState music() const override { return musicState_; }

protected:
    void listenerChanged() override {
        if (!engine_) return;
        const Listener& l = listener();
        ma_engine_listener_set_position(engine_.get(), 0, l.position.x, l.position.y, l.position.z);
        ma_engine_listener_set_direction(engine_.get(), 0, l.forward.x, l.forward.y, l.forward.z);
        ma_engine_listener_set_world_up(engine_.get(), 0, l.up.x, l.up.y, l.up.z);
    }

public:

    // Each frame: the voices' times, the finished ones gone, the music's place and fade.
    void update(float dt) override {
        for (Voice& v : voices_) ma_sound_get_cursor_in_seconds(&v.sound->sound, &v.info.time);
        std::erase_if(voices_, [](const Voice& v) { return !v.info.params.loop && !v.info.paused && ma_sound_at_end(&v.sound->sound); });
        if (!music_) return;
        if (!musicState_.loop && ma_sound_at_end(&music_->sound)) return endMusic();
        ma_sound_get_cursor_in_seconds(&music_->sound, &musicState_.position);
        if (musicState_.paused) return;
        if (stopping_) {
            musicState_.fade -= dt * fadeRate_;
            if (musicState_.fade <= 0.0f) return endMusic();
        } else if (musicState_.fade < 1.0f) {
            musicState_.fade = std::min(1.0f, musicState_.fade + dt * fadeRate_);
        }
        ma_sound_set_volume(&music_->sound, musicState_.fade);
    }

    std::string describe() const override {
        std::string out = AudioService::describe();
        if (engine_) out += "  device: miniaudio, " + std::to_string(ma_engine_get_sample_rate(engine_.get())) + " Hz\n";
        return out;
    }

protected:
    void busChanged(Bus bus) override {
        if (!engine_) return;
        if (bus == Bus::Master) return void(ma_engine_set_volume(engine_.get(), heardVolume(Bus::Master)));
        if (ma_sound_group* g = group(bus)) ma_sound_group_set_volume(g, busMuted(bus) ? 0.0f : busVolume(bus));
    }

private:
    // An ma_sound must not move once made, so each lives on the heap; uninitialised with its owner.
    struct Sound {
        ma_sound sound{};
        bool ready = false;
        ~Sound() {
            if (ready) ma_sound_uninit(&sound);
        }
    };
    struct Voice {
        VoiceInfo info;
        std::unique_ptr<Sound> sound;
    };

    ma_sound_group* group(Bus bus) const { return groups_[static_cast<int>(bus)].get(); }
    Voice* find(VoiceId id) {
        for (Voice& v : voices_)
            if (v.info.id == id) return &v;
        return nullptr;
    }
    // 3D: inverse distance (Godot's AudioStreamPlayer3D): full volume within minDistance, then
    // min / distance; the fall stops at maxDistance (0: never).
    static void place(ma_sound* s, const PlayParams& p) {
        ma_sound_set_spatialization_enabled(s, MA_TRUE);
        ma_sound_set_attenuation_model(s, ma_attenuation_model_inverse);
        ma_sound_set_rolloff(s, 1.0f);
        ma_sound_set_min_distance(s, std::max(0.01f, p.minDistance));
        ma_sound_set_max_distance(s, p.maxDistance > 0.0f ? std::max(p.minDistance, p.maxDistance) : std::numeric_limits<float>::max());
        const glm::vec3 at = p.position.value_or(glm::vec3(0.0f));
        ma_sound_set_position(s, at.x, at.y, at.z);
    }
    void endMusic() {
        music_.reset();
        musicState_ = {};
        stopping_ = false;
    }

    std::unique_ptr<ma_engine> engine_;
    std::array<std::unique_ptr<ma_sound_group>, kBusCount> groups_{}; // [0] unused: the master is the engine's volume
    std::vector<Voice> voices_;
    VoiceId nextId_ = 1;
    std::unique_ptr<Sound> music_;
    MusicState musicState_;
    float fadeRate_ = 0.0f;
    bool stopping_ = false;
};

} // namespace

void registerMiniaudio() {
    registerBackend<AudioService>("miniaudio", [] { return std::make_unique<MiniaudioAudio>(); });
    // The one in use from now on, unless this is a hidden test window (silent) or another was chosen.
    CVar* backend = cvars().find("snd_backend");
    if (backend && !hiddenRun() && backend->value == AudioService::kDefaultBackend) cvars().set("snd_backend", "miniaudio");
}

} // namespace dangine
