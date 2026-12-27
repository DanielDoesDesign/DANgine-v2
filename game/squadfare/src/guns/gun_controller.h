#pragma once
// The player's guns (gameplay/guns/GunController.gd): the left mouse button fires the active weapon
// from the player towards the aim (the cursor's ground point), else along the way the player faces.
// sf_fire and sf_weapon drive it from the console.
#include <dangine/registry.h>

#include <glm/vec3.hpp>
#include <string>

namespace dangine {
struct Scene;
}

namespace squadfare {

class GunController {
public:
    void init(dangine::Scene& scene); // the sf_fire and sf_weapon commands
    // The fixed tick. canFire false: the click is someone else's (placing a building).
    void update(dangine::Scene& scene, const glm::vec3* aim, bool canFire);
    // Launches a projectile from the player towards `target` (or along the view without one).
    dangine::EntityId fireFromPlayer(dangine::Scene& scene, const std::string& projectile, const glm::vec3* target);

private:
    std::string weapon_ = "disc"; // a projectile name (projectiles.csv)
};

} // namespace squadfare
