#pragma once
// Audio (docs/engine/audio.md): a service (services.h) with swappable backends. The API is the
// engine's; a backend makes the sound. The core has three: `miniaudio` (the real sound, the default),
// `null` (does nothing) and `simulated` (silent: voices and music run on a clock, so tools and tests see
// them play and end; hidden and scripted runs use it). The cvar snd_backend picks one by name.
//
//   AudioService& a = audio();
//   const VoiceId v = a.play("disc_shoot", {.bus = Bus::Sfx, .pitch = 0.95f, .position = muzzle});
//   a.playMusic("music/Misc/theme.mp3", 1.0f);  // a 1 s fade in, looping
//   a.setBusVolume(Bus::Music, 0.5f);
//
// Sounds and tracks are named by their file under assets/ ("sounds/disc_shoot.wav"), or by the file's
// stem alone when it is unique ("disc_shoot"); audioAssets() lists them.
#include <dangine/services.h>

#include <glm/vec3.hpp>

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace dangine {

enum class Bus { Master, Music, Sfx, Ui };
inline constexpr int kBusCount = 4;
const char* busName(Bus bus); // "master", "music", "sfx", "ui"
std::optional<Bus> busFromName(std::string_view name);

using VoiceId = std::uint32_t; // 0: none (the sound was not played)

struct PlayParams {
    Bus bus = Bus::Sfx;
    float volume = 1.0f; // times the bus's
    float pitch = 1.0f;  // speed (1: as recorded)
    bool loop = false;
    std::optional<glm::vec3> position; // in the world (3D, heard from the listener); none: 2D
    // 3D: full volume within minDistance metres, then min / distance (inverse distance, as Godot's
    // AudioStreamPlayer3D with its unit_size); the fall stops at maxDistance (0: never).
    float minDistance = 10.0f, maxDistance = 0.0f;
};

struct VoiceInfo {
    VoiceId id = 0;
    std::string sound; // its asset name
    PlayParams params;
    float time = 0.0f, length = 0.0f; // seconds in, and its length (0: unknown)
    bool paused = false;
};

struct MusicState {
    std::string track; // "" none
    bool playing = false, paused = false, loop = true;
    float position = 0.0f, length = 0.0f; // seconds (length 0: unknown)
    float fade = 1.0f;                    // the fade's volume now (0..1)
};

// A sound or music file under assets/.
struct AudioAsset {
    std::string name;      // its path under assets/, '/' separated ("sounds/disc_shoot.wav")
    std::string path;      // on disk
    bool music = false;    // under assets/music (else assets/sounds)
    std::string format;    // "wav", "mp3", "ogg", "flac"
    std::uintmax_t bytes = 0;
    float length = 0.0f;   // seconds, when known (WAV and MP3: from their headers)
    int channels = 0, rate = 0; // when known
};

class AudioService : public Service {
public:
    static constexpr const char* kServiceName = "audio";
    static constexpr const char* kDefaultBackend = "simulated";
    static std::unique_ptr<AudioService> makeNull();

    using Service::stop; // the service's own stop (at exit), beside stop(voice)

    // Sounds.
    virtual VoiceId play(std::string_view sound, const PlayParams& params = {}) = 0;
    virtual void stop(VoiceId voice) = 0;
    virtual void stopAll() = 0; // every voice (not the music)
    virtual void setPaused(VoiceId voice, bool paused) = 0;
    virtual void setVolume(VoiceId voice, float volume) = 0;
    virtual void setPitch(VoiceId voice, float pitch) = 0;
    virtual void setPosition(VoiceId voice, const glm::vec3& position) = 0;
    virtual std::vector<VoiceInfo> voices() const = 0;

    // Music: one track at a time; a new one replaces it.
    virtual void playMusic(std::string_view track, float fadeIn = 0.0f, bool loop = true) = 0;
    virtual void stopMusic(float fadeOut = 0.0f) = 0;
    virtual void pauseMusic(bool paused) = 0;
    virtual void seekMusic(float seconds) = 0;
    virtual MusicState music() const = 0;

    // Where the sound is heard from: audioListenerSystem sets it each frame (an AudioListener entity,
    // else the drawn camera). Kept by the service, so a swap keeps it.
    struct Listener {
        glm::vec3 position{0.0f}, forward{0.0f, 0.0f, -1.0f}, up{0.0f, 1.0f, 0.0f};
    };
    void setListener(const glm::vec3& position, const glm::vec3& forward, const glm::vec3& up);
    const Listener& listener() const { return listener_; }

    // Buses: kept by the service itself, so a swap keeps them (takeOver).
    void setBusVolume(Bus bus, float volume);
    float busVolume(Bus bus) const { return buses_[static_cast<int>(bus)].volume; }
    void setBusMuted(Bus bus, bool muted);
    bool busMuted(Bus bus) const { return buses_[static_cast<int>(bus)].muted; }
    float heardVolume(Bus bus) const; // the bus's volume times the master's, 0 when either is muted

    void takeOver(Service& previous) override; // the buses, and the music where it was
    std::string describe() const override;

protected:
    virtual void busChanged(Bus bus) {} // a backend applies the new volume
    virtual void listenerChanged() {}   // a backend applies listener()

private:
    struct BusState {
        float volume = 1.0f;
        bool muted = false;
    };
    std::array<BusState, kBusCount> buses_{};
    Listener listener_;
};

// The audio service (services().get<AudioService>()).
AudioService& audio();

// Mixes: the bus volumes and mutes under a name, kept apart for each face that plays sound. The buses
// play the active one (applied each frame). The game's is "game": its volumes are the snd_* cvars,
// saved with the player's settings (settings.h). A tool keeps its own and makes it active while it
// shows: the editor's "quick" (Quick Edit) and "studio" (editor/audio_player.h), saved with the
// editor's settings; useMix(kGameMix) gives the game its sound back. Changing a mix never touches
// another.
struct Mix {
    std::array<float, kBusCount> volume{1.0f, 1.0f, 1.0f, 1.0f};
    std::array<bool, kBusCount> muted{};
};
inline constexpr const char* kGameMix = "game";
Mix& mix(std::string_view name);        // made on first use: every bus at 1, none muted
void useMix(std::string_view name);     // the buses play it from the next frame
const std::string& activeMix();

// The library: every sound and music file under the game's assets (the source tree's when the game
// set one, as the data tables), sorted by name. Read again by refreshAudioAssets().
const std::vector<AudioAsset>& audioAssets();
void refreshAudioAssets();
const AudioAsset* findAudioAsset(std::string_view name); // by its name, or a unique stem
// A sound file outside the game's assets (the studio's watched folders): playable by its path, which is its
// name ('/' separated). Kept apart: not in audioAssets(), so the game and Quick Edit list only the game's own.
// Registered once; the same entry on later calls. nullptr when it is not a sound file.
const AudioAsset* addAudioFile(const std::string& path);
// A WAV file's length, channels and rate from its header (false: not a WAV it can read).
bool readWavInfo(const std::string& path, float& length, int& channels, int& rate);
// An MP3's from its first frame: a Xing / Info frame count (VBR), else the size over the bitrate (CBR).
bool readMp3Info(const std::string& path, float& length, int& channels, int& rate);

// The core backends, the cvars (snd_backend; snd_master, snd_music, snd_sfx, snd_ui: the game's mix), the commands
// (snd_backends, snd_list, snd_play, snd_stop, snd_music, snd_voices) and the watches (snd_voices,
// snd_music_pos, snd_music_playing). The engine calls it at start.
void registerAudio();

} // namespace dangine
