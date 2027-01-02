#include "guns/projectiles/projectiles.h"

#include "common/dot_sprite.h"

#include <dangine/combat/projectile.h>
#include <dangine/components.h>
#include "data/reflection.h"

#include <dangine/data_tables.h>
#include <dangine/design.h>
#include <dangine/log.h>
#include <dangine/particles/particles.h>
#include <dangine/prefab_files.h>
#include <dangine/primitives.h>
#include <dangine/scene.h>

#include <map>
#include <string>
#include <utility>

#include <vector>

namespace squadfare {

using namespace dangine;
namespace cb = dangine::combat;

namespace {
// What each projectile looks like, by id; read with the projectiles (trackProjectiles).
std::map<std::string, ProjectileLook, std::less<>>& projectileLooks() {
    static std::map<std::string, ProjectileLook, std::less<>> looks;
    return looks;
}
} // namespace

void trackProjectiles() {
    static const bool tracked = [] {
        registerSquadfareReflection();
        onDataTableChanged("projectiles", [](const DataTable&) {
            projectileLooks().clear();
            for (const std::string& id : prefabFilesOf("projectiles")) {
                cb::Projectile p;
                if (!readPrefabComponent(id, p)) log::warn("squadfare: {} has no Projectile component", prefabFilePath(id));
                p.spec.name = id;
                cb::defineProjectile(p.spec);
                readPrefabComponent(id, projectileLooks()[id]);
            }
        });
        return true;
    }();
    (void)tracked;
}

void Projectiles::init(particles::ParticleSystem& particles) {
    trackProjectiles();
    particles_ = &particles;
    particles.define({.name = "impact", .count = 6, .speedMin = 0.5f, .speedMax = 1.5f, .lifeMin = 0.15f, .lifeMax = 0.3f,
                      .sizeStart = 0.05f, .sizeEnd = 0.02f, .colorStart = {0.8f, 0.8f, 0.75f, 1.0f}, .colorEnd = {0.5f, 0.5f, 0.5f, 1.0f},
                      .gravity = 4.0f, .drag = 3.0f, .spread = 70.0f});
    cb::onImpact([&particles](Scene&, const cb::Impact& i) {
        particles::BurstSpec spec = *particles.find("impact");
        spec.direction = i.normal;
        particles.burst(spec, i.at + i.normal * 0.02f);
    });
}

bool projectileMesh(const ProjectileLook& look, MeshData& out) {
    if (look.mesh == ProjectileMesh::Cylinder) out = prim::cylinder(look.radius, look.radius, look.height, 16);
    else if (look.mesh == ProjectileMesh::Sphere) out = prim::sphere(look.radius, look.radius * 2.0f, 10, 6);
    else if (look.mesh == ProjectileMesh::Design) {
        design::Design d;
        std::string error;
        if (!design::load(look.design, d, &error)) {
            log::warn("squadfare: projectile design '{}': {}", look.design, error);
            return false;
        }
        out = design::mesh(d);
    } else return false;
    return !out.vertices.empty();
}

namespace {
// The look's mesh or dot, and its shadow. Each mesh is uploaded once, and again when its look changes.
void addLook(Scene& scene, EntityId e, const ProjectileLook& look) {
    static Renderer* uploadedFor = nullptr;
    static std::map<std::string, Draw3D> meshes;
    if (uploadedFor != scene.renderer) meshes.clear(), uploadedFor = scene.renderer;
    Registry& reg = scene.registry;
    const std::string key = describe(*typeOf<ProjectileLook>(), &look);
    auto mesh = meshes.find(key);
    if (mesh == meshes.end() && look.mesh != ProjectileMesh::Dot) {
        MeshData data;
        // A design brings its own colours; a plain shape takes the look's.
        if (projectileMesh(look, data)) mesh = meshes.emplace(key, prim::draw3D(*scene.renderer, data, look.mesh == ProjectileMesh::Design ? glm::vec3(1.0f) : look.colour)).first;
    }
    if (mesh != meshes.end()) reg.add<Draw3D>(e, mesh->second);
    else reg.add<SpriteVisual>(e, {.texture = dotSprite(*scene.renderer, look.colour), .size = glm::vec2(look.radius * 2.0f), .lift = -look.radius,
                                   .minLight = 0.6f, .facing = SpriteFacing::Camera, .depthOffset = 0.1f});
    if (look.shadow > 0.0f) reg.add<BlobShadow>(e, {.radius = look.shadow});
}
} // namespace

void registerProjectilePrefabs() {
    static const bool done = (finishPrefabsWith<ProjectileLook>([](Scene& scene, EntityId e, const PrefabComponents&) {
        if (scene.renderer) addLook(scene, e, *scene.registry.get<ProjectileLook>(e));
    }), true);
    (void)done;
}

void Projectiles::dress(Scene& scene) {
    if (!scene.renderer) return;
    Registry& reg = scene.registry;
    std::vector<std::pair<EntityId, std::string>> fresh; // added after the loop (a new store would move under it)
    reg.each<cb::Projectile>([&](EntityId e, cb::Projectile& p) {
        if (!reg.has<PrevPose>(e)) fresh.emplace_back(e, p.spec.name);
    });
    static const ProjectileLook kDot;
    for (const auto& [e, name] : fresh) {
        const auto it = projectileLooks().find(name);
        const ProjectileLook& look = it == projectileLooks().end() ? kDot : it->second;
        const Transform& t = *reg.get<Transform>(e);
        reg.add<PrevPose>(e, {t.position, t.yawDeg}); // drawn blended between ticks, as the camera
        addLook(scene, e, look);
        if (!look.effect.empty()) {
            if (const particles::EffectPtr fx = particles::effect(look.effect)) particles_->attach(e, fx); // stops when it is gone
        }
    }
}

} // namespace squadfare
