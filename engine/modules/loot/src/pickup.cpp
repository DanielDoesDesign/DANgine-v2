#include <dangine/loot/pickup.h>

#include <dangine/components.h>
#include <dangine/console.h>
#include <dangine/devtools.h>

#include <algorithm>
#include <cmath>
#include <format>
#include <stdexcept>

namespace dangine::loot {

namespace detail {
void clearTables(); // loot_table.cpp
}

namespace {
constexpr float kPi = 3.14159265358979f;

struct State {
    PickupSettings settings;
    LootRng rng;
    LootStats stats;
    std::vector<DroppedFn> dropped;
    std::vector<CollectedFn> collected;
};
State& state() {
    static State s;
    return s;
}
} // namespace

PickupSettings& pickupSettings() { return state().settings; }
LootRng& lootRng() { return state().rng; }
LootStats& lootStats() { return state().stats; }
void onDropped(DroppedFn fn) { state().dropped.push_back(std::move(fn)); }
void onCollected(CollectedFn fn) { state().collected.push_back(std::move(fn)); }
void clearSubscribers() { state().dropped.clear(), state().collected.clear(); }

std::vector<EntityId> dropItems(Scene& scene, const std::vector<Drop>& drops, const glm::vec3& at) {
    State& st = state();
    Registry& reg = scene.registry;
    std::vector<EntityId> out;
    const std::size_t n = drops.size();
    for (std::size_t i = 0; i < n; ++i) {
        // Evenly round a circle, starting west (the source: Vector3.LEFT turned about up).
        const float angle = 2.0f * kPi * static_cast<float>(i) / static_cast<float>(n);
        const glm::vec3 out2(-std::cos(angle), 0.0f, std::sin(angle));
        const EntityId e = reg.create();
        reg.add<Transform>(e, {.position = at + glm::vec3(0.0f, st.rng.unit() * 0.3f, 0.0f)});
        const Pickup& p = reg.add<Pickup>(e, {.item = drops[i].item, .count = drops[i].count,
                                              .velocity = glm::vec3(0.0f, st.settings.upSpeed, 0.0f) + out2 * st.settings.outSpeed,
                                              .delay = st.settings.delay});
        const Pickup copy = p;
        ++st.stats.dropped;
        for (std::size_t k = 0; k < st.dropped.size(); ++k) st.dropped[k](scene, e, copy);
        out.push_back(e);
    }
    return out;
}

std::vector<EntityId> dropLoot(Scene& scene, const std::string& table, const glm::vec3& at) {
    const LootTable* t = findLootTable(table);
    if (!t) return {};
    return dropItems(scene, roll(*t, state().rng), at);
}

void lootSystem(Scene& scene, float dt) {
    State& st = state();
    const PickupSettings& cfg = st.settings;
    Registry& reg = scene.registry;
    struct Near { EntityId e; glm::vec3 at; float radius; };
    std::vector<Near> collectors;
    reg.each<Collector, Transform>([&](EntityId e, Collector& c, Transform& t) { collectors.push_back({e, t.position, c.radius}); });
    struct Got { EntityId collector; std::string item; int count; };
    std::vector<Got> got; // told after the loop: subscribers may add entities

    reg.each<Pickup, Transform>([&](EntityId e, Pickup& p, Transform& t) {
        if (p.target != kNoEntity) {
            const Transform* to = reg.get<Transform>(p.target);
            if (!to) { // the collector went away: fall again
                p.target = kNoEntity, p.landed = false;
                return;
            }
            p.arcTime += dt;
            const float k = cfg.arcDuration > 0.0f ? std::clamp(p.arcTime / cfg.arcDuration, 0.0f, 1.0f) : 1.0f;
            const float eased = std::pow(k, cfg.attractCurve);
            const glm::vec3 end = to->position + glm::vec3(0.0f, 0.3f, 0.0f);
            t.position = p.arcStart + (end - p.arcStart) * eased + glm::vec3(0.0f, cfg.arcHeight * std::sin(k * kPi), 0.0f);
            if (k >= 1.0f) {
                got.push_back({p.target, p.item, p.count});
                reg.destroy(e);
            }
            return;
        }
        p.age += dt;
        if (!p.landed) {
            p.velocity.y -= cfg.gravity * dt;
            const glm::vec3 move = p.velocity * dt;
            const float len = glm::length(move);
            RayHit hit;
            if (len > 1e-6f && scene.world.collision.raycast(t.position, move / len, len, hit)) {
                if (hit.normal.y > 0.5f) { // ground: it lies there
                    t.position = hit.point;
                    p.velocity = glm::vec3(0.0f);
                    p.landed = true;
                } else { // a wall: drop straight down from it
                    t.position = hit.point + hit.normal * 0.01f;
                    p.velocity.x = p.velocity.z = 0.0f;
                }
            } else {
                t.position += move;
            }
            if (p.age > 10.0f) p.landed = true; // nothing below: give up falling
        }
        if (p.age < p.delay) return;
        float best = 1e30f;
        for (const Near& c : collectors) {
            const float d = glm::length(t.position - c.at);
            if (d <= c.radius && d < best) best = d, p.target = c.e;
        }
        if (p.target != kNoEntity) p.arcStart = t.position, p.arcTime = 0.0f;
    });
    for (const Got& g : got) {
        ++st.stats.collected;
        for (std::size_t k = 0; k < st.collected.size(); ++k) st.collected[k](scene, g.collector, g.item, g.count);
    }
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
} // namespace

void registerLoot(Scene& scene, std::uint64_t seed) {
    State& st = state();
    st.rng.seed(seed);
    st.stats = {};
    Scene* sc = &scene;
    watch("lt_pickups", [sc] { return static_cast<double>(sc->registry.count<Pickup>()); }, "loot: pickups lying in the world (or flying to a collector)");
    watch("lt_dropped", [] { return static_cast<double>(lootStats().dropped); }, "loot: pickups dropped since start");
    watch("lt_collected", [] { return static_cast<double>(lootStats().collected); }, "loot: pickups collected since start");
    Console& con = console();
    con.addCommand("lt_drop", "lt_drop <table> [x y z]: roll a loot table and drop it at a point (default: the player's feet)",
                   [sc](const Console::Args& a, std::string& out) {
                       if (a.size() < 2) return void(out += "usage: lt_drop <table> [x y z]\n");
                       glm::vec3 at(0.0f);
                       if (a.size() >= 5) {
                           if (!number(a[2], at.x) || !number(a[3], at.y) || !number(a[4], at.z)) return void(out += "usage: lt_drop <table> [x y z]\n");
                       } else if (const Transform* t = sc->registry.get<Transform>(sc->playerEntity)) {
                           at = t->position;
                       }
                       if (!findLootTable(a[1])) return void(out += std::format("no loot table '{}'\n", a[1]));
                       out += std::format("{} dropped\n", dropLoot(*sc, a[1], at).size());
                   });
    con.addCommand("lt_roll", "lt_roll <table> [times=1]: roll a loot table and print the results (drops nothing)",
                   [](const Console::Args& a, std::string& out) {
                       const LootTable* t = a.size() > 1 ? findLootTable(a[1]) : nullptr;
                       if (!t) return void(out += "usage: lt_roll <table> [times]\n");
                       float times = 1.0f;
                       if (a.size() > 2) number(a[2], times);
                       for (int i = 0; i < static_cast<int>(times); ++i) {
                           for (const Drop& d : roll(*t, state().rng)) out += std::format("{} x{}  ", d.item, d.count);
                           out += "\n";
                       }
                   });
    con.addCommand("lt_seed", "lt_seed <n>: reseed the loot generator (the same seed, the same drops)",
                   [](const Console::Args& a, std::string& out) {
                       float s = 0.0f;
                       if (a.size() < 2 || !number(a[1], s)) return void(out += "usage: lt_seed <n>\n");
                       state().rng.seed(static_cast<std::uint64_t>(s));
                       out += "ok\n";
                   });
}

void resetLoot() {
    State& st = state();
    st.dropped.clear();
    st.collected.clear();
    st.stats = {};
    st.settings = {};
    detail::clearTables();
}

} // namespace dangine::loot
