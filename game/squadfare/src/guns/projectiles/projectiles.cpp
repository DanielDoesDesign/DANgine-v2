#include "guns/projectiles/projectiles.h"

#include "common/dot_sprite.h"

#include <dangine/combat/projectile.h>
#include <dangine/components.h>
#include "data/reflection.h"

#include <dangine/data_tables.h>
#include <dangine/design.h>
#include <dangine/log.h>
#include <dangine/particles/particles.h>
#include <dangine/primitives.h>
#include <dangine/scene.h>

#include <utility>

#include <vector>

namespace squadfare {

using namespace dangine;
namespace cb = dangine::combat;

void trackProjectiles() {
    static const bool tracked = [] {
        registerSquadfareReflection();
        onDataTableChanged("projectiles", [](const DataTable& t) {
            const auto contacts = [](cb::ProjectileSpec& p, const DataTable& t, int row) {
                p.onHit = cb::parseOnContact(t.getString(row, "on_hit"), p.onHit);
                p.onWorld = cb::parseOnContact(t.getString(row, "on_world"), p.onWorld);
                p.onExpire = cb::parseOnContact(t.getString(row, "on_expire"), p.onExpire);
            };
            for (const cb::ProjectileSpec& p : readRows<cb::ProjectileSpec>(t, contacts)) cb::defineProjectile(p);
        });
        return true;
    }();
    (void)tracked;
}

void Projectiles::init(particles::ParticleSystem& particles) {
    trackProjectiles();
    particles_ = &particles;
    onDataTableChanged("projectile_visuals", [this](const DataTable& t) {
        looks_.clear();
        meshes_.clear(); // made again with the new sizes and colours
        for (int row = 0; row < t.rowCount(); ++row) looks_[t.getString(row, "id")] = readLook(t, row);
    });
    particles.define({.name = "impact", .count = 6, .speedMin = 0.5f, .speedMax = 1.5f, .lifeMin = 0.15f, .lifeMax = 0.3f,
                      .sizeStart = 0.05f, .sizeEnd = 0.02f, .colorStart = {0.8f, 0.8f, 0.75f, 1.0f}, .colorEnd = {0.5f, 0.5f, 0.5f, 1.0f},
                      .gravity = 4.0f, .drag = 3.0f, .spread = 70.0f});
    cb::onImpact([&particles](Scene&, const cb::Impact& i) {
        particles::BurstSpec spec = *particles.find("impact");
        spec.direction = i.normal;
        particles.burst(spec, i.at + i.normal * 0.02f);
    });
}

Projectiles::Look Projectiles::readLook(const DataTable& t, int row) {
    Look l;
    l.mesh = t.getString(row, "mesh", "dot");
    l.radius = t.getFloat(row, "radius", 0.07f), l.height = t.getFloat(row, "height", 0.0f);
    l.design = t.getString(row, "design");
    l.colour = {t.getFloat(row, "r", 1.0f), t.getFloat(row, "g", 1.0f), t.getFloat(row, "b", 1.0f)};
    l.shadow = t.getFloat(row, "shadow", 0.05f);
    l.effect = t.getString(row, "effect");
    return l;
}

bool Projectiles::lookMesh(const Look& look, MeshData& out) {
    if (look.mesh == "cylinder") out = prim::cylinder(look.radius, look.radius, look.height, 16);
    else if (look.mesh == "sphere") out = prim::sphere(look.radius, look.radius * 2.0f, 10, 6);
    else if (look.mesh == "design") {
        design::Design d;
        std::string error;
        if (!design::load(look.design, d, &error)) {
            log::warn("squadfare: projectile_visuals design '{}': {}", look.design, error);
            return false;
        }
        out = design::mesh(d);
    } else return false;
    return !out.vertices.empty();
}

void Projectiles::dress(Scene& scene) {
    if (!scene.renderer) return;
    Registry& reg = scene.registry;
    std::vector<std::pair<EntityId, std::string>> fresh; // added after the loop (a new store would move under it)
    reg.each<cb::Projectile>([&](EntityId e, cb::Projectile& p) {
        if (!reg.has<PrevPose>(e)) fresh.emplace_back(e, p.spec.name);
    });
    static const Look kDot;
    for (const auto& [e, name] : fresh) {
        const auto it = looks_.find(name);
        const Look& look = it == looks_.end() ? kDot : it->second;
        const Transform& t = *reg.get<Transform>(e);
        reg.add<PrevPose>(e, {t.position, t.yawDeg}); // drawn blended between ticks, as the camera
        auto mesh = meshes_.find(name);
        if (mesh == meshes_.end() && look.mesh != "dot") {
            MeshData data;
            // A design brings its own colours; a plain shape takes the row's.
            if (lookMesh(look, data)) mesh = meshes_.emplace(name, prim::draw3D(*scene.renderer, data, look.mesh == "design" ? glm::vec3(1.0f) : look.colour)).first;
        }
        if (mesh != meshes_.end()) {
            reg.add<Draw3D>(e, mesh->second);
        } else {
            reg.add<SpriteVisual>(e, {.texture = dotSprite(*scene.renderer, look.colour), .size = glm::vec2(look.radius * 2.0f), .lift = -look.radius,
                                      .minLight = 0.6f, .facing = SpriteFacing::Camera, .depthOffset = 0.1f});
        }
        if (look.shadow > 0.0f) reg.add<BlobShadow>(e, {.radius = look.shadow});
        if (!look.effect.empty()) {
            if (const particles::EffectPtr fx = particles::effect(look.effect)) particles_->attach(e, fx); // stops when it is gone
        }
    }
}

} // namespace squadfare
