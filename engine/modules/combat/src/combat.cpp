#include <dangine/combat/combat.h>

#include "state.h"

#include <dangine/component_shapes.h>
#include <dangine/console.h>
#include <dangine/cvar.h>
#include <dangine/devtools.h>
#include <dangine/prefab_files.h>
#include <dangine/reflect.h>

#include <format>
#include <stdexcept>

namespace dangine::combat {

namespace detail {
State& state() {
    static State s;
    return s;
}
} // namespace detail

CombatStats& stats() { return detail::state().stats; }

void combatSystem(Scene& scene, float dt) {
    explosionSystem(scene, dt); // first: an explosion a projectile sets off starts growing next tick
    projectileSystem(scene, dt);
}

void resetCombat() {
    detail::State& st = detail::state();
    CVar* ff = st.friendlyFire;
    st = {};
    st.friendlyFire = ff;
}

namespace {
bool number(const std::string& text, float& out) {
    try {
        std::size_t used = 0;
        out = std::stof(text, &used);
        return used == text.size();
    } catch (const std::exception&) {
        return false;
    }
}

// Three numbers from a[at..at+2].
bool vec3At(const Console::Args& a, std::size_t at, glm::vec3& v) {
    return a.size() >= at + 3 && number(a[at], v.x) && number(a[at + 1], v.y) && number(a[at + 2], v.z);
}
} // namespace

void registerCombatReflection() {
    static bool done = false;
    if (done) return;
    done = true;
    DANGINE_REFLECT_COMPONENT(Health, DANGINE_FIELD(value), DANGINE_FIELD(max));
    DANGINE_REFLECT_COMPONENT(Hurtbox, DANGINE_FIELD(radius, "Radius", 0.0f, 2.0f), DANGINE_FIELD(height, "Height", 0.0f, 4.0f));
    DANGINE_REFLECT_COMPONENT(Team, DANGINE_FIELD(id, "Team", 0.0f, 8.0f));
    // A projectile as a prefab: the values of its spec, the flight itself left out.
    {
        using Self = ProjectileSpec;
        const auto contact = [](const char* name, OnContact Self::*at) { return reflect::choice(name, at, {"explode", "stop", "pass", "bounce"}); };
        std::vector<FieldInfo> fields{DANGINE_FIELD(speed), DANGINE_FIELD(lifetime), DANGINE_FIELD(radius), DANGINE_FIELD(gravity),
                                      DANGINE_FIELD(bounce, "Bounce", 0.0f, 1.0f), DANGINE_FIELD(damage), DANGINE_FIELD(knockback), DANGINE_FIELD(damp),
                                      DANGINE_FIELD(hitType), contact("onHit", &Self::onHit), contact("onWorld", &Self::onWorld),
                                      contact("onExpire", &Self::onExpire), DANGINE_FIELD(explosion), DANGINE_FIELD(health), DANGINE_FIELD(impactDamage)};
        for (FieldInfo& f : fields) f.at = [inSpec = f.at](void* p) { return inSpec(&static_cast<Projectile*>(p)->spec); };
        reflectComponent<Projectile>("Projectile", std::move(fields));
    }
    // A prefab file gives the health a thing has at most: it starts with all of it, unless the file says less.
    finishPrefabsWith<Health>([](Scene& s, EntityId e, const PrefabComponents& file) {
        const auto h = file.find("Health");
        if (h == file.end() || !h->contains("value")) s.registry.get<Health>(e)->value = s.registry.get<Health>(e)->max;
    });
}

void registerCombat(Scene& scene) {
    registerCombatReflection();
    // Where hits find it: the hurtbox's upright capsule (drawn as its cylinder), red.
    registerComponentShape<Hurtbox>("Hurtbox", [](const Hurtbox& h, const Registry&, EntityId, ShapeList& out) {
        out.push_back(ComponentShape::cylinder(glm::vec3(0.0f), h.radius, h.height, {1.0f, 0.35f, 0.3f, 1.0f}));
    });
    detail::State& st = detail::state();
    st.stats = {};
    st.friendlyFire = cvars().add("cb_friendly_fire", "2",
                                  "combat: hits between allies (same team, or team 0): 0 none, 1 knockback only, 2 full damage");
    Scene* sc = &scene;
    watch("cb_projectiles", [sc] { return static_cast<double>(sc->registry.count<Projectile>()); }, "combat: projectiles in flight");
    watch("cb_explosions", [sc] { return static_cast<double>(sc->registry.count<Explosion>()); }, "combat: explosions still growing");
    watch("cb_fired", [] { return static_cast<double>(stats().fired); }, "combat: projectiles launched since start");
    watch("cb_explosions_total", [] { return static_cast<double>(stats().explosions); }, "combat: explosions started since start");
    watch("cb_hits", [] { return static_cast<double>(stats().hits); }, "combat: hits landed since start (knockback-only included)");
    watch("cb_last_explosion_x", [] { return stats().lastExplosion.x; }, "combat: where the last explosion started, x");
    watch("cb_last_explosion_y", [] { return stats().lastExplosion.y; }, "combat: where the last explosion started, y");
    watch("cb_last_explosion_z", [] { return stats().lastExplosion.z; }, "combat: where the last explosion started, z");
    watch("cb_kills", [] { return static_cast<double>(stats().kills); }, "combat: hits that took a Health to 0");
    watch("cb_last_damage", [] { return static_cast<double>(stats().lastDamage); }, "combat: hit points the last landed hit took");
    watch("cb_last_target", [] { return static_cast<double>(stats().lastTarget); }, "combat: the entity the last landed hit struck");

    Console& con = console();
    con.addCommand("cb_fire", "cb_fire <projectile> x y z dx dy dz: launch a defined projectile from a point along a direction",
                   [sc](const Console::Args& a, std::string& out) {
                       glm::vec3 at, dir;
                       if (a.size() < 8 || !vec3At(a, 2, at) || !vec3At(a, 5, dir)) return void(out += "usage: cb_fire <projectile> x y z dx dy dz\n");
                       const EntityId e = fire(*sc, a[1], at, dir);
                       out += e ? std::format("entity {}\n", e) : std::format("no projectile '{}' (cb_list)\n", a[1]);
                   });
    con.addCommand("cb_drop", "cb_drop <projectile> x y z: put a defined projectile at a point, at rest (a grenade to wait out its fuse)",
                   [sc](const Console::Args& a, std::string& out) {
                       glm::vec3 at;
                       if (a.size() < 5 || !vec3At(a, 2, at)) return void(out += "usage: cb_drop <projectile> x y z\n");
                       const ProjectileSpec* spec = findProjectile(a[1]);
                       if (!spec) return void(out += std::format("no projectile '{}' (cb_list)\n", a[1]));
                       out += std::format("entity {}\n", fire(*sc, *spec, at, glm::vec3(0.0f)));
                   });
    con.addCommand("cb_explode", "cb_explode <explosion> x y z: set off a defined explosion at a point",
                   [sc](const Console::Args& a, std::string& out) {
                       glm::vec3 at;
                       if (a.size() < 5 || !vec3At(a, 2, at)) return void(out += "usage: cb_explode <explosion> x y z\n");
                       const ExplosionSpec* spec = findExplosion(a[1]);
                       if (!spec) return void(out += std::format("no explosion '{}' (cb_list)\n", a[1]));
                       out += std::format("entity {}\n", explode(*sc, *spec, at));
                   });
    con.addCommand("cb_hit", "cb_hit <entity|player> <damage> [type] [team]: deal a hit (teams and friendly fire apply)",
                   [sc](const Console::Args& a, std::string& out) {
                       float damage = 0.0f, team = static_cast<float>(kNoTeam);
                       if (a.size() < 3 || !number(a[2], damage) || (a.size() > 4 && !number(a[4], team)))
                           return void(out += "usage: cb_hit <entity|player> <damage> [type] [team]\n");
                       float id = 0.0f;
                       const EntityId target = a[1] == "player" ? sc->playerEntity : number(a[1], id) ? static_cast<EntityId>(id) : kNoEntity;
                       const Hit h = applyHit(*sc, {.target = target, .sourceTeam = static_cast<int>(team), .damage = damage,
                                                    .type = a.size() > 3 ? a[3] : "command"});
                       out += std::format("{}: dealt {}, health {}{}\n", hitResultName(h.result), h.dealt, h.healthAfter, h.killed ? " (killed)" : "");
                   });
    con.addCommand("cb_list", "cb_list: the defined projectiles and explosions", [](const Console::Args&, std::string& out) {
        for (const auto& [name, p] : detail::state().projectiles)
            out += std::format("projectile {}: speed {} damage {} knockback {} life {} explosion '{}'\n", name, p.speed, p.damage,
                               p.knockback, p.lifetime, p.explosion);
        for (const auto& [name, x] : detail::state().explosions)
            out += std::format("explosion {}: radius {} damage {} knockback {} powers {}/{}\n", name, x.radius, x.maxDamage,
                               x.knockback, x.damagePower, x.knockbackPower);
    });
}

} // namespace dangine::combat
