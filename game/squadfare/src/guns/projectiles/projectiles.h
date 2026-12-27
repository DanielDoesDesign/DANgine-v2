#pragma once
// The projectiles (gameplay/guns/Projectiles/: Bullet, Disc, Grenade, and the plasma ball and mortar
// shell beside their guns): assets/data/projectiles.csv defines them in the engine's combat module,
// which flies them. Here also what they look like: a coloured dot with a shadow, and a puff of
// impact dust where one meets a wall or the floor.
#include <glm/vec3.hpp>

#include <map>
#include <string>

namespace dangine {
struct Scene;
}
namespace dangine::particles {
class ParticleSystem;
}

namespace squadfare {

// Defines (again) every projectile in the table: what sf_reload_data calls.
void loadProjectiles(const std::string& path = "assets/data/projectiles.csv");

class Projectiles {
public:
    // Loads the table, defines the "impact" burst, subscribes to impacts.
    void init(dangine::particles::ParticleSystem& particles, const std::string& path = "assets/data/projectiles.csv");
    // Dresses projectiles fired since the last tick with their sprite.
    void dress(dangine::Scene& scene);

private:
    std::map<std::string, glm::vec3> colours_;
};

} // namespace squadfare
