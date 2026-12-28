// Combat's sounds (combat_sounds.h).
#include "combat/combat_sounds.h"

#include "guns/gun.h"

#include <dangine/combat/explosion.h>
#include <dangine/combat/projectile.h>
#include <dangine/components.h>
#include <dangine/scene.h>
#include <dangine/scene_node.h>
#include <dangine/sound.h>

#include <algorithm>
#include <string>

namespace squadfare {

using namespace dangine;
namespace cb = dangine::combat;

namespace {
constexpr float kMinSoundImpulse = 0.5f; // grenade.gd's min_sound_impulse
constexpr float kSoundCooldown = 0.1f;   // and its sound_cooldown, seconds
constexpr float kGunSoundHeight = 0.2f;  // the muzzle's (gun_controller.cpp's kMuzzleHeight)

// When a projectile's bounce last sounded (its age then).
struct BounceSound {
    float lastAge = -1.0f;
};

EntityId gunSoundOf(Scene& scene, EntityId shooter) {
    for (EntityId c : childrenOf(scene, shooter))
        if (scene.registry.has<SoundEmitter>(c)) return c;
    const EntityId e = scene.registry.create();
    scene.registry.add<Name>(e, {"gun_sound"});
    scene.registry.add<Transform>(e, {.position = {0.0f, kGunSoundHeight, 0.0f}});
    scene.registry.add<SoundEmitter>(e);
    attachChild(scene, shooter, e);
    return e;
}
} // namespace

void playGunSound(Scene& scene, EntityId shooter, const GunSpec& gun) {
    const std::string event = gun.id + "_fire";
    if (!findSoundEvent(event)) return;
    emitSound(scene, gunSoundOf(scene, shooter), event);
}

void registerCombatSounds() {
    cb::onImpact([](Scene& scene, const cb::Impact& i) {
        if (!i.bounced || i.impulse <= kMinSoundImpulse || !scene.registry.alive(i.projectile)) return;
        const std::string event = i.spec.name + "_bounce";
        if (!findSoundEvent(event)) return;
        BounceSound* b = scene.registry.get<BounceSound>(i.projectile);
        if (!b) b = &scene.registry.add<BounceSound>(i.projectile);
        if (b->lastAge >= 0.0f && i.age - b->lastAge < kSoundCooldown) return;
        b->lastAge = i.age;
        const float t = std::clamp((i.impulse - kMinSoundImpulse) / 4.5f, 0.0f, 1.0f);
        const float db = -18.0f + (-4.0f - -18.0f) * t; // the event's own volume is 0 dB: this is the source's volume_db
        emitSound(scene, i.projectile, event, db);
    });
    cb::onExplode([](Scene&, const cb::ExplosionSpec& spec, const glm::vec3& at) { playSoundEvent(spec.name, at); });
}

} // namespace squadfare
