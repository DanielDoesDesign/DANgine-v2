#pragma once
// The projectiles (gameplay/guns/Projectiles/: Bullet, Disc, Grenade, and the plasma ball and mortar
// shell beside their guns): assets/data/projectiles.csv defines them in the engine's combat module,
// which flies them. Here also what they look like (assets/data/projectile_visuals.csv: the source's
// meshes, the disc a flat blue cylinder with its shadow on the ground, the grenade a brown sphere,
// the rest a coloured dot; the effect each streams), and a puff of impact dust where one meets a wall
// or the floor.
#include <glm/vec3.hpp>

#include <dangine/components.h>

#include <map>
#include <string>

namespace dangine {
struct Scene;
}
namespace dangine::particles {
class ParticleSystem;
}

namespace squadfare {

// Defines every projectile in projectiles.csv (the engine's table store), and again after every change
// to the table (a reflected field per column, data/reflection.cpp; on_hit/on_world/on_expire parsed).
void trackProjectiles();

class Projectiles {
public:
    // Loads the table, defines the "impact" burst, subscribes to impacts.
    void init(dangine::particles::ParticleSystem& particles);
    // Dresses projectiles fired since the last tick with their mesh or dot, shadow and effect.
    void dress(dangine::Scene& scene);

    // A projectile's look (projectile_visuals.csv).
    struct Look {
        std::string mesh = "dot"; // cylinder, sphere, dot
        float radius = 0.07f, height = 0.0f;
        glm::vec3 colour{1.0f};
        float shadow = 0.05f;     // the blob shadow's radius (0: none)
        std::string effect;       // assets/effects/<name>.json, streamed while it flies
    };

private:
    dangine::particles::ParticleSystem* particles_ = nullptr;
    std::map<std::string, Look, std::less<>> looks_;
    std::map<std::string, dangine::Draw3D, std::less<>> meshes_; // made once per projectile kind
};

} // namespace squadfare
