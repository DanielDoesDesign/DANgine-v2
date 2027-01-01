#pragma once
// The projectiles (gameplay/guns/Projectiles/: Bullet, Disc, Grenade, and the plasma ball and mortar
// shell beside their guns): assets/data/projectiles.csv defines them in the engine's combat module,
// which flies them. Here also what they look like (assets/projectiles/<id>.json ("visual"): the source's
// meshes, the grenade a brown sphere, the rest a coloured dot; the disc a design from the studio's
// Mockup (assets/designs/<name>.json); the effect each streams), and a puff of impact
// dust where one meets a wall or the floor. A mesh points along its flight: the combat module turns and
// tilts each projectile to its velocity, and it keeps the roll the gun's muzzle gave it (its up).
#include <glm/vec3.hpp>

#include <dangine/components.h>

#include <map>
#include <string>

namespace dangine {
class DataTable;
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

    // A projectile's look (the projectile's file).
    struct Look {
        std::string mesh = "dot"; // cylinder, sphere, design, dot
        float radius = 0.07f, height = 0.0f;
        std::string design;       // mesh "design": assets/designs/<design>.json, in its own colours
        glm::vec3 colour{1.0f};
        float shadow = 0.05f;     // the blob shadow's radius (0: none)
        std::string effect;       // assets/effects/<name>.json, streamed while it flies
    };

    // The table's row as a Look.
    static Look readLook(const dangine::DataTable& t, int row);
    // A mesh look's shape in the projectile's own space (+z its front, +y the up of the muzzle it left);
    // false for a dot, or a design that does not load (logged).
    static bool lookMesh(const Look& look, dangine::MeshData& out);

private:
    dangine::particles::ParticleSystem* particles_ = nullptr;
    std::map<std::string, Look, std::less<>> looks_;
    std::map<std::string, dangine::Draw3D, std::less<>> meshes_; // made once per projectile kind
};

} // namespace squadfare
