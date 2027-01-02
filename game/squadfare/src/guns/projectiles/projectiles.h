#pragma once
// The projectiles (gameplay/guns/Projectiles/: Bullet, Disc, Grenade, and the plasma ball and mortar
// shell beside their guns), a prefab file each (assets/prefabs/projectiles/<id>.json, dangine/prefab_files.h):
// its Projectile is defined in the engine's combat module, which flies it; its ProjectileLook is what it looks
// like (the source's meshes, the grenade a brown sphere, the rest a coloured dot; the disc a design from the
// studio's Mockup, assets/designs/<name>.json; the effect each streams). Here also a puff of impact dust where
// one meets a wall or the floor. A mesh points along its flight: the combat module turns and tilts each
// projectile to its velocity, and it keeps the roll the gun's muzzle gave it (its up).
#include <glm/vec3.hpp>

#include <dangine/components.h>

#include <string>

namespace dangine {
struct Scene;
}
namespace dangine::particles {
class ParticleSystem;
}

namespace squadfare {

// Defines every projectile that has a file, and again after every change to one.
void trackProjectiles();

enum class ProjectileMesh { Dot, Sphere, Cylinder, Design };
struct ProjectileLook {
    ProjectileMesh mesh = ProjectileMesh::Dot;
    float radius = 0.07f, height = 0.0f;
    std::string design;       // mesh Design: assets/designs/<design>.json, in its own colours
    glm::vec3 colour{1.0f};
    float shadow = 0.05f;     // the blob shadow's radius (0: none)
    std::string effect;       // assets/effects/<name>.json, streamed while it flies
};
// A mesh look's shape in the projectile's own space (+z its front, +y the up of the muzzle it left);
// false for a dot, or a design that does not load (logged).
bool projectileMesh(const ProjectileLook& look, dangine::MeshData& out);
// A projectile's prefab made as an entity shows its look (the studio's bench). Once.
void registerProjectilePrefabs();

class Projectiles {
public:
    // Reads the files, defines the "impact" burst, subscribes to impacts.
    void init(dangine::particles::ParticleSystem& particles);
    // Dresses projectiles fired since the last tick with their mesh or dot, shadow and effect.
    void dress(dangine::Scene& scene);

private:
    dangine::particles::ParticleSystem* particles_ = nullptr;
};

} // namespace squadfare
