// MusicPlayer (sound.h): the scene's music, handed between its players by priority.
#include <dangine/sound.h>

#include <dangine/log.h>
#include <dangine/profiler.h>
#include <dangine/scene.h>

#include <climits>
#include <random>

namespace dangine {

namespace {
bool g_suspended = false;
MusicState g_held; // the music when the players were suspended (their place, should it change at once)

std::string assetName(const std::string& file) {
    const AudioAsset* a = findAudioAsset(file);
    return a ? a->name : file;
}

int randomTrack(int count, int avoid) {
    static std::mt19937 rng{std::random_device{}()};
    if (count < 2) return 0;
    int pick = std::uniform_int_distribution<int>(0, count - 2)(rng);
    return pick >= avoid && avoid >= 0 ? pick + 1 : pick; // never `avoid` twice running
}

// Plays the player's track (from resumeAt, when set); false when the backend did not start it.
bool start(MusicPlayer& mp, const SoundEvent& ev, float fade) {
    AudioService& a = audio();
    const bool playlist = ev.files.size() > 1;
    a.playMusic(ev.files[static_cast<std::size_t>(mp.track)], fade, !playlist); // one track loops
    if (a.music().track.empty()) {
        log::warn("audio: music '{}' did not start ({})", mp.event, ev.files[static_cast<std::size_t>(mp.track)]);
        return false;
    }
    if (mp.resumeAt > 0.0f) a.seekMusic(mp.resumeAt);
    mp.resumeAt = -1.0f;
    return true;
}
} // namespace

void suspendMusicPlayers(bool on) {
    if (on && !g_suspended) g_held = audio().music();
    g_suspended = on;
}
bool musicPlayersSuspended() { return g_suspended; }

void musicPlayerSystem(Scene& scene) {
    DANGINE_ZONE("music players");
    if (g_suspended) { // the owner keeps its place and lets go (the music is someone else's now)
        AudioService& a = audio();
        scene.registry.each<MusicPlayer>([&](EntityId, MusicPlayer& mp) {
            if (!mp.owns) return;
            mp.owns = false;
            const SoundEvent* ev = findSoundEvent(mp.event);
            if (!ev || mp.track < 0 || mp.track >= static_cast<int>(ev->files.size())) return;
            const std::string mine = assetName(ev->files[static_cast<std::size_t>(mp.track)]);
            if (const MusicState m = a.music(); m.track == mine) mp.resumeAt = m.position;
            else if (g_held.track == mine) mp.resumeAt = g_held.position;
        });
        return;
    }
    EntityId best = kNoEntity;
    int top = INT_MIN;
    scene.registry.each<MusicPlayer>([&](EntityId e, MusicPlayer& mp) {
        if (mp.priority > top) top = mp.priority, best = e;
    });
    if (best == kNoEntity) return; // no player: the music stays as it is
    AudioService& a = audio();
    MusicPlayer& mp = *scene.registry.get<MusicPlayer>(best);
    const SoundEvent* ev = mp.event.empty() ? nullptr : findSoundEvent(mp.event);

    // A player that had the music and lost it keeps its place.
    scene.registry.each<MusicPlayer>([&](EntityId e, MusicPlayer& other) {
        if (e == best || !other.owns) return;
        other.owns = false;
        const MusicState m = a.music();
        const SoundEvent* oe = findSoundEvent(other.event);
        if (oe && other.track >= 0 && other.track < static_cast<int>(oe->files.size()) && m.track == assetName(oe->files[static_cast<std::size_t>(other.track)]))
            other.resumeAt = m.position;
    });

    const int count = ev ? static_cast<int>(ev->files.size()) : 0;
    if (!mp.owns) {
        mp.owns = true;
        if (count == 0) {
            if (!mp.event.empty()) log::warn("audio: no music event '{}' (snd_events)", mp.event);
            return a.stopMusic(mp.fade);
        }
        if (mp.track < 0 || mp.track >= count) mp.track = mp.shuffle ? randomTrack(count, -1) : 0, mp.resumeAt = -1.0f;
        if (!start(mp, *ev, mp.fade)) mp.track = -1;
        return;
    }
    // A playlist goes on when its track ends (Godot's LOOP_PLAYLIST); a single track loops by itself.
    if (count < 2 || mp.track < 0) return;
    const MusicState m = a.music();
    if (!m.track.empty()) return; // still playing (or something else is: snd_music)
    mp.track = mp.shuffle ? randomTrack(count, mp.track) : (mp.track + 1) % count;
    if (!start(mp, *ev, 0.0f)) mp.track = -1;
}

} // namespace dangine
