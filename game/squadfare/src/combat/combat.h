#pragma once
// Squadfare's combat, wired together: the engine's dangine_combat, dangine_loot and dangine_particles
// modules, and the game's parts, each in the source's place:
//   common/     hit_flash, hurtbox (knockback), death_drop, death, damage_labels, team
//   guns/       projectiles/, explosions/, gun_controller
//   items/      loot_table, dropped_item
//   gameplay_elements/training_target
// This only owns them and runs them in order. docs/engine/combat.md, "In Squadfare".
#include "common/damage_labels.h"
#include "gameplay_elements/training_target.h"
#include "guns/gun_controller.h"
#include "guns/projectiles/projectiles.h"
#include "items/dropped_item.h"

#include <dangine/particles/particles.h>
#include <dangine/scene.h>

namespace dangine::pixelcam {
class PixelCamera;
}

namespace squadfare {

class Combat {
public:
    // Registers the modules, loads the tables, subscribes the parts to the modules' events.
    void init(dangine::Scene& scene);
    // A new level: the last one's targets, numbers and effects went with it.
    void levelLoaded();
    // The fixed tick: every agent's guns (by its intent), the systems, dressing new projectiles and
    // pickups.
    void update(dangine::Scene& scene, float dt);
    // The particles, after the level with its camera.
    void draw(dangine::Renderer& r, float alpha);
    // Floating damage numbers, inside the pixel camera's screen UI (beginScreenUI .. endScreenUI).
    void drawNumbers(const dangine::pixelcam::PixelCamera& camera, const dangine::Canvas2D& r) const { labels_.draw(camera, r); }
    // The particle pool, shared with the game's other effects (the jetpack's plume).
    dangine::particles::ParticleSystem& particles() { return particles_; }
    GunSystem& guns() { return guns_; }

private:
    dangine::particles::ParticleSystem particles_;
    Projectiles projectiles_;
    DroppedItems items_;
    DamageLabels labels_;
    TrainingTargets targets_;
    GunSystem guns_;
};

} // namespace squadfare
