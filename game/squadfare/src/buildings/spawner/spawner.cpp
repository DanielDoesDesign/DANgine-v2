#include "buildings/spawner/spawner.h"

#include "agents/agent_factory.h"
#include "agents/archetypes.h"
#include "buildings/building.h"
#include "buildings/spawner/spawner_difficulty.h"

#include <dangine/combat/damage.h>
#include <dangine/components.h>
#include <dangine/console.h>
#include <dangine/data_table.h>
#include <dangine/devtools.h>
#include <dangine/log.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <format>
#include <utility>

namespace squadfare {

using namespace dangine;
namespace cb = dangine::combat;

namespace {
constexpr int kMaxQueue = 200; // spawner.gd's MAX_SPAWN_QUEUE

float unit(std::uint32_t& s) { // [0, 1), xorshift32
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return static_cast<float>(s >> 8) / static_cast<float>(1u << 24);
}

// Where a spawner lets its mobs out: just past its box, in front (+z turned by its yaw).
glm::vec2 doorOf(const Transform& t, const Building& b) {
    const float y = glm::radians(t.yawDeg), reach = b.size.z * 0.5f + 0.75f;
    return {t.position.x + std::sin(y) * reach, t.position.z + std::cos(y) * reach};
}

int gSpawned = 0;
} // namespace

void queueWave(Spawner& sp) {
    const SpawnerDifficulty* d = sp.mode == SpawnMode::Difficulty ? spawnerDifficulty(sp.difficulty) : nullptr;
    if (!d) { // Simple (or no table): one mob
        if (static_cast<int>(sp.queue.size()) < kMaxQueue) sp.queue.push_back(sp.archetype);
        return;
    }
    for (int n = 0; n < d->quantity && static_cast<int>(sp.queue.size()) < kMaxQueue; ++n)
        sp.queue.push_back(pickArchetype(*d, unit(sp.rng), sp.archetype));
    for (std::size_t i = sp.queue.size(); i > 1; --i) std::swap(sp.queue[i - 1], sp.queue[static_cast<std::size_t>(unit(sp.rng) * static_cast<float>(i))]);
}

void spawnNow(Spawner& sp) {
    queueWave(sp);
    sp.timer = 0.0f;
}

void registerSpawners(Scene& scene, Occupancy& occ) {
    Scene* s = &scene;
    // A spawner's settings from its level entry's props (the source's names).
    scene.levelHooks.entityParams = [prev = std::move(scene.levelHooks.entityParams)](Scene& sc, EntityId e, const nlohmann::json& entry, int index) {
        if (prev) prev(sc, e, entry, index);
        Spawner* sp = sc.registry.get<Spawner>(e);
        if (!sp) return;
        const nlohmann::json props = entry.value("props", nlohmann::json::object());
        sp->period = props.value("time_to_spawn_minutes", 3.0f) * 60.0f;
        sp->difficulty = props.value("difficulty_level", 5);
        sp->interval = props.value("spawn_interval", 0.1f);
        sp->onStart = props.value("spawn_on_start", false);
        sp->mode = props.value("spawn_mode", 1) == 0 ? SpawnMode::Simple : SpawnMode::Difficulty;
        if (const std::string id = props.value("archetype_id", std::string()); !id.empty()) sp->archetype = id;
        if (const std::string f = props.value("selected_field", std::string()); !f.empty()) sp->field = f;
        sp->enabled = props.value("process_mode", 0) != 4; // Godot's PROCESS_MODE_DISABLED
        sp->rng ^= static_cast<std::uint32_t>(index + 1) * 2654435761u;
    };
    console().addCommand("sf_wave", "sf_wave [archetype n]: every working spawner queues a wave now (or n mobs of an archetype)",
                         [s](const Console::Args& a, std::string& out) {
                             int queued = 0;
                             s->registry.each<Spawner>([&](EntityId, Spawner& sp) {
                                 if (!sp.enabled) return;
                                 const std::size_t before = sp.queue.size();
                                 if (a.size() > 2 && findMobArchetype(a[1]))
                                     for (int n = std::atoi(a[2].c_str()); n > 0; --n) sp.queue.push_back(a[1]);
                                 else queueWave(sp);
                                 queued += static_cast<int>(sp.queue.size() - before);
                             });
                             out += std::format("{} mobs queued\n", queued);
                         });
    watch("sf_spawners", [s] {
        double n = 0;
        s->registry.each<Spawner>([&](EntityId, Spawner& sp) { n += sp.enabled; });
        return n;
    }, "Squadfare: spawners working");
    watch("sf_spawn_queue", [s] {
        double n = 0;
        s->registry.each<Spawner>([&](EntityId, Spawner& sp) { n += static_cast<double>(sp.queue.size()); });
        return n;
    }, "Squadfare: mobs waiting in the spawners' queues");
    watch("sf_spawned", [] { return static_cast<double>(gSpawned); }, "Squadfare: mobs the spawners let out (this session)");
    (void)occ;
}

void spawnerSystem(Scene& scene, Occupancy& occ, float dt) {
    struct Out { std::string id, field; glm::vec2 at; };
    std::vector<Out> out; // spawned after the loop
    scene.registry.each<Spawner, Building, Transform, cb::Health>([&](EntityId, Spawner& sp, Building& b, Transform& t, cb::Health& h) {
        if (!sp.enabled || h.dead) return;
        if (!sp.started) {
            sp.started = true;
            if (sp.onStart) queueWave(sp);
        }
        if ((sp.timer += dt) >= sp.period) sp.timer = 0.0f, queueWave(sp);
        if (sp.queue.empty() || (sp.drain -= dt) > 0.0f) return;
        sp.drain = sp.interval;
        out.push_back({sp.queue.front(), sp.field, doorOf(t, b)});
        sp.queue.erase(sp.queue.begin());
    });
    for (const Out& o : out)
        if (const MobArchetype* m = findMobArchetype(o.id))
            gSpawned += spawnMob(scene, occ, *m, o.at, {.field = o.field, .stayAwake = true}) != kNoEntity;
}

} // namespace squadfare
