#include "mobs.h"

#include <dangine/components.h>
#include <dangine/console.h>
#include <dangine/devtools.h>
#include <dangine/sleep.h>

#include <cmath>
#include <cstdlib>
#include <format>
#include <vector>

namespace squadfare {

using namespace dangine;

namespace {
std::uint32_t gSeed = 12345; // every spawn draws from it, so a scenario's mobs are the same each run

std::uint32_t next(std::uint32_t& s) { // xorshift32
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return s;
}
float unit(std::uint32_t& s) { return static_cast<float>(next(s) >> 8) / static_cast<float>(1u << 24); } // [0, 1)

// A mob at `at` (x / z; it stands on the ground and takes the nearest free cell). kNoEntity when the
// grid is full.
EntityId spawnMob(Scene& scene, Occupancy& occ, glm::vec2 at, bool awake) {
    auto& reg = scene.registry;
    const EntityId e = reg.create();
    const glm::vec3 p(at.x, occ.ground.heightAt(at.x, at.y), at.y);
    reg.add<Name>(e, {"sf_mob"});
    reg.add<Transform>(e, {.position = p});
    reg.add<PrevPose>(e, {.position = p});
    reg.add<ProbedBody>(e);
    reg.add<Wander>(e, {.rng = next(gSeed) | 1u});
    if (awake) reg.add<StayAwake>(e);
    if (!placeOccupant(scene, occ, e)) {
        reg.destroy(e);
        return kNoEntity;
    }
    return e;
}

std::vector<EntityId> mobs(Registry& reg) {
    std::vector<EntityId> out;
    reg.each<Wander>([&](EntityId e, Wander&) { out.push_back(e); });
    return out;
}
} // namespace

void registerMobs(Scene& scene, Occupancy& occ) {
    Scene* s = &scene;
    Occupancy* o = &occ;
    console().addCommand("sf_mobs", "sf_mobs <n> [awake] | clear: spawn n wandering benchmark mobs on random free cells (awake: never sleep), or remove them",
                         [s, o](const Console::Args& a, std::string& out) {
                             if (a.size() < 2) { // a[0] is the command's name
                                 out += std::format("{} mobs\n", s->registry.count<Wander>());
                                 return;
                             }
                             if (a[1] == "clear") {
                                 for (const EntityId e : mobs(s->registry)) releaseOccupant(*s, *o, e), s->registry.destroy(e);
                                 out += "mobs cleared\n";
                                 return;
                             }
                             const int n = std::atoi(a[1].c_str());
                             const bool awake = a.size() > 2 && a[2] == "awake";
                             const glm::vec2 lo = o->grid.min(), size = o->grid.max() - lo;
                             int made = 0;
                             for (int i = 0; i < n; ++i) {
                                 glm::vec2 at = lo + glm::vec2(unit(gSeed), unit(gSeed)) * size;
                                 for (int tries = 0; tries < 20 && o->ground.blocked && o->ground.blocked({at.x, 0, at.y}, {at.x, 0, at.y}); ++tries)
                                     at = lo + glm::vec2(unit(gSeed), unit(gSeed)) * size; // not inside a wall
                                 made += spawnMob(*s, *o, at, awake) != kNoEntity;
                             }
                             out += std::format("spawned {} of {} mobs ({} in all)\n", made, n, s->registry.count<Wander>());
                         });
    console().addCommand("sf_mob", "sf_mob x z [awake]: spawn one wandering benchmark mob at (x, z) (awake: never sleeps)",
                         [s, o](const Console::Args& a, std::string& out) {
                             if (a.size() < 3) {
                                 out += "usage: sf_mob x z [awake]\n";
                                 return;
                             }
                             const glm::vec2 at(std::strtof(a[1].c_str(), nullptr), std::strtof(a[2].c_str(), nullptr));
                             const EntityId e = spawnMob(*s, *o, at, a.size() > 3 && a[3] == "awake");
                             out += e == kNoEntity ? std::string("no free cell\n") : std::format("mob {}\n", e);
                         });
    watch("sf_mobs", [s] { return static_cast<double>(s->registry.count<Wander>()); }, "benchmark mobs (sf_mobs)");
}

void wanderSystem(Scene& scene, float dt) {
    auto& reg = scene.registry;
    reg.each<Wander, ProbedBody>([&](EntityId e, Wander& w, ProbedBody& b) {
        if (reg.has<Asleep>(e)) return;
        w.timer -= dt;
        if (w.timer > 0.0f) return;
        w.timer = 1.0f + 2.0f * unit(w.rng);
        if (unit(w.rng) < 0.2f) { // a pause
            b.velocity.x = b.velocity.z = 0.0f;
            return;
        }
        const float a = unit(w.rng) * 6.2831853f;
        b.velocity.x = std::cos(a) * w.speed;
        b.velocity.z = std::sin(a) * w.speed;
    });
}

} // namespace squadfare
