#pragma once
// Squadfare's combat (step 14): its weapons and loot as data (assets/data/weapons.csv, loot.csv) on
// the engine's dangine_combat, dangine_loot and dangine_particles modules, and what hits, deaths,
// blasts and pickups mean here: a white flash and sparks on a hit, floating damage numbers, loot
// from a kill, the player's coins. Firing is along the player's view (aiming with the cursor ray
// comes with the camera rig); knockback travels in the hit events until the movement controller
// takes it. docs/engine/combat.md, "In Squadfare".
#include <dangine/particles/particles.h>
#include <dangine/scene.h>

#include <map>
#include <string>
#include <vector>

namespace dangine::pixelcam {
class PixelCamera;
}

namespace squadfare {

inline constexpr int kPlayerTeam = 1, kEnemyTeam = 2; // combat Team ids

// The floor under a point: a ray down the collision world from just above it (y itself when none).
float groundBelow(const dangine::Scene& scene, const glm::vec3& at);

// A game component: the loot table an entity drops when it dies.
struct LootDrop {
    std::string table;
};

class Combat {
public:
    // Loads the tables, registers the modules, subscribes to their events; commands and watches.
    void init(dangine::Scene& scene);
    // The fixed tick: the player's combat parts, firing (left mouse button, at `aim`: the free
    // cursor's ground point, else the way the player faces), the systems, the floating numbers,
    // dressing new projectiles and pickups with sprites.
    // canFire false: the click is someone else's (placing a building).
    void update(dangine::Scene& scene, float dt, const glm::vec3* aim = nullptr, bool canFire = true);
    // The particles, after the level with its camera.
    void draw(dangine::Renderer& r, float alpha);
    // The particle pool, shared with the game's other effects (the jetpack's plume).
    dangine::particles::ParticleSystem& particles() { return particles_; }
    // Floating damage numbers, inside the pixel camera's screen UI (beginScreenUI .. endScreenUI).
    void drawNumbers(dangine::pixelcam::PixelCamera& camera, dangine::Renderer& r) const;

    // Launches a weapon from the player towards `target` (or along the view without one).
    dangine::EntityId fireFromPlayer(dangine::Scene& scene, const std::string& weapon, const glm::vec3* target);
    // A training dummy (enemy team 2 by default) standing on the floor at (x, z).
    dangine::EntityId spawnTarget(dangine::Scene& scene, float x, float z, int health, int team, const std::string& loot);

private:
    struct Number {
        glm::vec3 at{0.0f};
        int value = 0;
        float age = 0.0f;
    };
    dangine::TextureHandle dot(dangine::Renderer& r, const glm::vec3& rgb); // a small round sprite, made once per colour

    dangine::Scene* scene_ = nullptr;
    dangine::particles::ParticleSystem particles_;
    std::vector<Number> numbers_;
    std::vector<dangine::EntityId> targets_; // in spawn order (watches sf_target_hp_*)
    std::map<std::string, int> items_;     // collected by the player
    std::map<std::string, glm::vec3> colours_; // projectile and item sprite colours
    std::map<int, dangine::TextureHandle> dots_;
    std::string weapon_ = "disc";
};

} // namespace squadfare
