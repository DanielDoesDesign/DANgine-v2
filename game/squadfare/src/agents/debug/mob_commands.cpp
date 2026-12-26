#include "agents/debug/mob_commands.h"

#include "agents/agent_factory.h"
#include "agents/brain/melee_enemy_brain.h"
#include "agents/weapon/melee_attack.h"

#include <dangine/ai/brain.h>
#include <dangine/ai/navigation.h>
#include <dangine/console.h>
#include <dangine/devtools.h>

#include <glm/geometric.hpp>
#include <cstdlib>
#include <format>
#include <vector>

namespace squadfare {

using namespace dangine;

namespace {
std::uint32_t gPlaceSeed = 12345; // where sf_mobs puts them: the same each run

float unit() { // [0, 1), xorshift32
    gPlaceSeed ^= gPlaceSeed << 13;
    gPlaceSeed ^= gPlaceSeed >> 17;
    gPlaceSeed ^= gPlaceSeed << 5;
    return static_cast<float>(gPlaceSeed >> 8) / static_cast<float>(1u << 24);
}

template <class Tag> std::vector<EntityId> all(Registry& reg) {
    std::vector<EntityId> out;
    reg.each<Tag>([&](EntityId e, Tag&) { out.push_back(e); });
    return out;
}

template <class Tag> void clear(Scene& s, Occupancy& o) {
    for (const EntityId e : all<Tag>(s.registry)) releaseOccupant(s, o, e), s.registry.destroy(e);
}

// The newest zombie (the last spawned), or kNoEntity.
EntityId newestZombie(Registry& reg) {
    EntityId newest = kNoEntity;
    reg.each<MeleeEnemyTuning>([&](EntityId e, MeleeEnemyTuning&) { newest = e > newest ? e : newest; });
    return newest;
}

void registerSpawn(Scene* s, Occupancy* o) {
    console().addCommand("sf_spawn", "sf_spawn <archetype> x z [n]: n mobs of an archetype (assets/data/mobs.csv) around (x, z)",
                         [s, o](const Console::Args& a, std::string& out) {
                             const MobArchetype* m = a.size() > 1 ? findMobArchetype(a[1]) : nullptr;
                             if (!m || a.size() < 4) {
                                 out += "usage: sf_spawn <archetype> x z [n]; archetypes:";
                                 for (const MobArchetype& t : mobArchetypes()) out += " " + t.id;
                                 return void(out += "\n");
                             }
                             const glm::vec2 at(std::strtof(a[2].c_str(), nullptr), std::strtof(a[3].c_str(), nullptr));
                             const int n = a.size() > 4 ? std::atoi(a[4].c_str()) : 1;
                             int made = 0;
                             for (int i = 0; i < n; ++i) made += spawnMob(*s, *o, *m, at) != kNoEntity; // the grid spreads them
                             out += std::format("spawned {} of {} {}\n", made, n, m->id);
                         });
    console().addCommand("sf_zombies", "sf_zombies [clear]: how many mobs, or remove them all",
                         [s, o](const Console::Args& a, std::string& out) {
                             if (a.size() > 1 && a[1] == "clear") clear<MeleeEnemyTuning>(*s, *o);
                             out += std::format("{} mobs\n", s->registry.count<MeleeEnemyTuning>());
                         });
}

void registerBenchmark(Scene* s, Occupancy* o) {
    console().addCommand("sf_mobs", "sf_mobs <n> [awake] | clear: spawn n wandering benchmark mobs on random free cells (awake: never sleep), or remove them",
                         [s, o](const Console::Args& a, std::string& out) {
                             if (a.size() < 2) return void(out += std::format("{} mobs\n", s->registry.count<Wanderer>()));
                             if (a[1] == "clear") {
                                 clear<Wanderer>(*s, *o);
                                 return void(out += "mobs cleared\n");
                             }
                             const int n = std::atoi(a[1].c_str());
                             const bool awake = a.size() > 2 && a[2] == "awake";
                             const glm::vec2 lo = o->grid.min(), size = o->grid.max() - lo;
                             int made = 0;
                             for (int i = 0; i < n; ++i) {
                                 glm::vec2 at = lo + glm::vec2(unit(), unit()) * size;
                                 for (int tries = 0; tries < 20 && o->ground.blocked && o->ground.blocked({at.x, 0, at.y}, {at.x, 0, at.y}); ++tries)
                                     at = lo + glm::vec2(unit(), unit()) * size; // not inside a wall
                                 made += spawnWanderer(*s, *o, at, awake) != kNoEntity;
                             }
                             out += std::format("spawned {} of {} mobs ({} in all)\n", made, n, s->registry.count<Wanderer>());
                         });
    console().addCommand("sf_mob", "sf_mob x z [awake]: spawn one wandering benchmark mob at (x, z) (awake: never sleeps)",
                         [s, o](const Console::Args& a, std::string& out) {
                             if (a.size() < 3) return void(out += "usage: sf_mob x z [awake]\n");
                             const glm::vec2 at(std::strtof(a[1].c_str(), nullptr), std::strtof(a[2].c_str(), nullptr));
                             const EntityId e = spawnWanderer(*s, *o, at, a.size() > 3 && a[3] == "awake");
                             out += e == kNoEntity ? std::string("no free cell\n") : std::format("mob {}\n", e);
                         });
}

void registerInspect(Scene* s) {
    console().addCommand("sf_mobs_near", "sf_mobs_near x z r: the mobs within r of (x, z): position, brain state, target, flow vector",
                         [s](const Console::Args& a, std::string& out) {
                             if (a.size() < 4) return void(out += "usage: sf_mobs_near x z r\n");
                             const glm::vec2 at(std::strtof(a[1].c_str(), nullptr), std::strtof(a[2].c_str(), nullptr));
                             const float r = std::strtof(a[3].c_str(), nullptr);
                             s->registry.each<MeleeEnemyTuning, Brain, Transform>([&](EntityId e, MeleeEnemyTuning&, Brain& b, Transform& t) {
                                 if (glm::length(glm::vec2(t.position.x, t.position.z) - at) > r) return;
                                 Agent agent(*s, e);
                                 const glm::vec3 nav = navigate(agent);
                                 out += std::format("{} ({:.2f}, {:.2f}, {:.2f}) {} target {} nav ({:.2f}, {:.2f})\n", e, t.position.x, t.position.y,
                                                    t.position.z, b.state, b.board.target, nav.x, nav.z);
                             });
                         });
}

void registerWatches(Scene* s) {
    watch("sf_mobs", [s] { return static_cast<double>(s->registry.count<Wanderer>()); }, "benchmark mobs (sf_mobs)");
    watch("sf_zombies", [s] { return static_cast<double>(s->registry.count<MeleeEnemyTuning>()); }, "mobs (sf_spawn)");
    watch("sf_mob_state", [s] {
        const Brain* b = s->registry.get<Brain>(newestZombie(s->registry));
        if (!b) return -1.0;
        return b->state == "aggro" ? 1.0 : b->state == "attack" ? 2.0 : 0.0;
    }, "the newest mob's brain: 0 flow, 1 aggro, 2 attack (-1 none)");
    watch("sf_mob_x", [s] { const Transform* t = s->registry.get<Transform>(newestZombie(s->registry)); return t ? t->position.x : 0.0; }, "the newest mob's x");
    watch("sf_mob_z", [s] { const Transform* t = s->registry.get<Transform>(newestZombie(s->registry)); return t ? t->position.z : 0.0; }, "the newest mob's z");
    watch("sf_mob_dist", [s] {
        const Transform* t = s->registry.get<Transform>(newestZombie(s->registry));
        const Transform* p = s->registry.get<Transform>(s->playerEntity);
        if (!t || !p) return -1.0;
        return static_cast<double>(glm::length(glm::vec2(t->position.x - p->position.x, t->position.z - p->position.z)));
    }, "the newest mob's distance to the player, m (-1 none)");
    watch("sf_mob_swings", [s] { const MeleeAttack* w = s->registry.get<MeleeAttack>(newestZombie(s->registry)); return w ? w->swings : 0.0; }, "the newest mob's melee swings");
}
} // namespace

void registerMobCommands(Scene& scene, Occupancy& occ) {
    registerSpawn(&scene, &occ);
    registerBenchmark(&scene, &occ);
    registerWatches(&scene);
    registerInspect(&scene);
}

} // namespace squadfare
