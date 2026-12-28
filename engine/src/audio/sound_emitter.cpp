// SoundEmitter (sound.h): an entity's sounds, one voice at a time, following it.
#include <dangine/sound.h>

#include <dangine/profiler.h>
#include <dangine/scene.h>
#include <dangine/scene_node.h>

#include <algorithm>

namespace dangine {

namespace {
int g_playing = 0;
}

VoiceId emitSound(Scene& scene, EntityId e, std::string_view event, float volumeDb) {
    if (!scene.registry.alive(e)) return 0;
    SoundEmitter* em = scene.registry.get<SoundEmitter>(e);
    if (!em) em = &scene.registry.add<SoundEmitter>(e);
    em->started = true;
    if (em->voice) audio().stop(em->voice), em->voice = 0; // one at a time: a new play cuts the last
    const std::string_view id = event.empty() ? std::string_view(em->event) : event;
    em->voice = playSoundEvent(id, em->positional ? std::optional(worldPosition(scene, e)) : std::nullopt, volumeDb);
    return em->voice;
}

void soundEmitterSystem(Scene& scene) {
    DANGINE_ZONE("sound emitters");
    std::vector<VoiceId> live;
    bool listed = false;
    std::vector<EntityId> autoplay;
    g_playing = 0;
    scene.registry.each<SoundEmitter>([&](EntityId e, SoundEmitter& em) {
        if (!em.started && em.autoplay) return autoplay.push_back(e);
        if (!em.voice) return;
        if (!listed) { // the voices once a frame, only when an emitter has one
            for (const VoiceInfo& v : audio().voices()) live.push_back(v.id);
            std::sort(live.begin(), live.end());
            listed = true;
        }
        if (!std::binary_search(live.begin(), live.end(), em.voice)) return void(em.voice = 0); // it ended
        ++g_playing;
        if (em.positional) audio().setPosition(em.voice, worldPosition(scene, e));
    });
    for (EntityId e : autoplay)
        if (emitSound(scene, e)) ++g_playing;
}

int soundEmittersPlaying() { return g_playing; }

} // namespace dangine
