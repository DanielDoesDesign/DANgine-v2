#pragma once
// The music of Squadfare's scenes (AudioManager.gd's contexts, on the engine's MusicPlayer, sound.h):
//   the menu      menu_music (main_menu_music_path: Nylon Bomb's "Internalized Machine Fear");
//   a level       gameplay_music (gameplay_scene.gd's play_music_playlist: music_playlist.tres, in
//                 order from the first, the next after each);
//   paused        pause_music (pause_music_path: Fear Factory's "Refueled") over the level's, which
//                 waits where it was and goes on from there on resuming.
// The events are rows of assets/data/sounds.csv; loading keeps the music that plays (LOADING: pass).
#include <dangine/components.h>
#include <dangine/scene.h>
#include <dangine/sound.h>

#include <string>

namespace squadfare {

inline constexpr int kPauseMusicPriority = 10;

// An entity carrying the scene's MusicPlayer for `event`.
inline dangine::EntityId addSceneMusic(dangine::Scene& scene, std::string event, int priority = 0) {
    const dangine::EntityId e = scene.registry.create();
    scene.registry.add<dangine::Name>(e, {event});
    scene.registry.add<dangine::MusicPlayer>(e, {.event = std::move(event), .priority = priority});
    return e;
}

} // namespace squadfare
