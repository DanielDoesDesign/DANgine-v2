#pragma once
// Sounds as the game names them (docs/engine/audio.md): sound events, the SoundEmitter component and
// the MusicPlayer component, all over the audio service (audio.h).
//
// A sound event is a row of the data table `sounds` (assets/data/sounds.csv): what to play and how.
//   id            the name the game plays it by ("disc_launcher_fire", "grenade_bounce")
//   files         one or more sounds (';' between): one is picked at random each time it plays
//   bus           master, music, sfx (default) or ui
//   volume_db     its volume, dB (0: as recorded)
//   pitch         its speed (1: as recorded), plus a random 0..pitch_jitter each time it plays
//   min_distance  3D: full volume within it, metres; beyond, the volume falls as min / distance
//                 (Godot's inverse distance with unit_size: 10 m, its default)
//   max_distance  3D: the volume stops falling past it (0: never)
//
//   playSoundEvent("disc_explosion", at);           // a 3D one-shot where the explosion is
//   emitSound(scene, gun, "machine_gun_fire");       // on an entity: follows it, one voice at a time
//   scene.registry.add<MusicPlayer>(e, {.event = "gameplay_music"});
#include <dangine/audio.h>
#include <dangine/registry.h>

#include <glm/vec3.hpp>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace dangine {

struct Scene;

struct SoundEvent {
    std::string id;
    std::vector<std::string> files;
    Bus bus = Bus::Sfx;
    float volumeDb = 0.0f;
    float pitch = 1.0f, pitchJitter = 0.0f;
    float minDistance = 10.0f, maxDistance = 0.0f;
};

// The event (null: no such row, or no sounds table). Kept in step with the table.
const SoundEvent* findSoundEvent(std::string_view id);
// Every event, in the table's order.
const std::vector<SoundEvent>& soundEvents();
// The params one play of the event uses: its bus, volume (plus `volumeDb`), a jittered pitch, and
// its distances when `at` is given. `file` gets the sound picked from its files.
PlayParams soundEventParams(const SoundEvent& event, std::optional<glm::vec3> at, float volumeDb, std::string& file);
// Plays the event once: 2D, or 3D at `at`. 0 when it is unknown or has no files.
VoiceId playSoundEvent(std::string_view id, std::optional<glm::vec3> at = std::nullopt, float volumeDb = 0.0f);

float dbToVolume(float db); // 10^(db/20)

// Sounds made by an entity (Godot's AudioStreamPlayer3D): heard where the entity is (its world
// position, followed while the sound plays), one at a time (a new play cuts the one before, as
// Godot's max_polyphony 1). A sound still playing when the entity goes stays where it was.
struct SoundEmitter {
    std::string event;     // played by emitSound without an event, and by autoplay
    bool autoplay = false; // plays `event` once, the first frame the system sees it
    bool positional = true; // false: heard 2D, wherever the entity is
    VoiceId voice = 0;      // the sound playing now (0: none)
    bool started = false;
};

// Plays `event` (empty: the emitter's own) on `e`, adding a SoundEmitter when it has none. The voice
// (0: not played).
VoiceId emitSound(Scene& scene, EntityId e, std::string_view event = {}, float volumeDb = 0.0f);

// Autoplays new emitters and moves each playing voice to its entity (the host, every frame).
void soundEmitterSystem(Scene& scene);
int soundEmittersPlaying(); // the emitters whose sound played at the last soundEmitterSystem

// The music a scene wants (Godot's AudioManager contexts: the menu's track, the gameplay playlist,
// the pause track). The present player with the highest priority plays its event's files: one file
// loops; several are a playlist, played in turn (or shuffled), back to the first after the last.
// A player that loses the music to a higher one (paused over a level) keeps its place and resumes
// there when it plays again. A scene with no player leaves the music as it is; an empty event stops it.
struct MusicPlayer {
    std::string event;   // a sound event on the music bus (its files are the tracks)
    int priority = 0;
    bool shuffle = false; // the next track at random (never the same one twice running)
    float fade = 0.0f;    // seconds to fade in (its first track, and on resuming); an empty event fades out
    // Where it is (the system's):
    int track = -1;          // the file playing, of the event's
    float resumeAt = -1.0f;  // seconds into `track` to resume from (-1: from the start)
    bool owns = false;       // it is the one playing now
};

// Starts, follows and hands over the music between the scene's MusicPlayers (the host, every frame).
void musicPlayerSystem(Scene& scene);
// Suspended, the scene's MusicPlayers let the music go (someone else has it: the studio's audio
// player) and keep their place; released, the top one starts again where it was.
void suspendMusicPlayers(bool on);
bool musicPlayersSuspended();

// The sound commands (snd_events, snd_event) and the watch snd_emitters. The engine calls it.
void registerSoundEvents();

} // namespace dangine
