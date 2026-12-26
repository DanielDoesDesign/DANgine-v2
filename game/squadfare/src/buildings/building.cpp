#include "buildings/building.h"
#include "buildings/spawner.h"
#include "buildings/turret.h"

#include <dangine/console.h>
#include <dangine/combat/damage.h>
#include <dangine/combat/team.h>
#include <dangine/components.h>
#include <dangine/devtools.h>
#include <dangine/log.h>
#include <dangine/prefabs.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <format>

namespace squadfare {

using namespace dangine;
namespace cb = dangine::combat;

namespace {
constexpr int kTagBase = 0x5F000000; // collider tags: one per building (base + entity id)

struct Kind {
    const char* name;
    glm::vec3 size; // metres (the source's collision boxes)
    int health;     // the source's Health
    int cost;       // gold to build one (0: not built by players)
};
// commandBuilding.tscn (a stepped 3.4 m block), spawner.tscn (radius 1.37, 1.5 high), turret.tscn,
// generator.tscn.
constexpr std::array<Kind, 4> kKinds{{
    {"command", {3.4f, 3.5f, 3.4f}, 2000, 0},
    {"spawner", {2.7f, 1.5f, 2.7f}, 500, 0},
    {"turret", {1.0f, 1.2f, 1.0f}, 250, 5},
    {"generator", {0.8f, 1.0f, 0.8f}, 500, 0},
}};

const Kind* kindOf(std::string_view name) {
    for (const Kind& k : kKinds)
        if (name == k.name) return &k;
    return nullptr;
}

glm::vec3 teamTint(int team) {
    return team == 1 ? glm::vec3(0.55f, 0.75f, 1.2f) : team == 2 ? glm::vec3(1.25f, 0.5f, 0.45f) : glm::vec3(0.8f);
}

int teamOf(const nlohmann::json& entry) {
    const nlohmann::json& t = entry.contains("team") ? entry["team"] : entry.value("props", nlohmann::json::object()).value("team_id", nlohmann::json());
    if (t.is_number_integer()) return t.get<int>();
    if (t.is_string()) return std::atoi(t.get<std::string>().c_str());
    return 0;
}

const std::vector<std::string_view>& kindNames() {
    static const std::vector<std::string_view> names = [] {
        std::vector<std::string_view> n;
        for (const Kind& k : kKinds) n.emplace_back(k.name);
        return n;
    }();
    return names;
}

constexpr ParamSpec kBuildingParams[] = {
    {"team", ParamKind::Text, "0", "the side: 1 allies (the player's), 2 enemies, 0 none"},
};

EntityId spawnBuilding(Scene& scene, const Kind& k, const glm::vec3& at, float yawDeg) {
    Registry& reg = scene.registry;
    const EntityId e = reg.create();
    reg.add<Name>(e, {k.name});
    reg.add<Transform>(e, {.position = at, .yawDeg = yawDeg, .scale = k.size});
    if (const ModelAsset* model = scene.assets.model(*scene.renderer, "assets/models/box.obj")) reg.add<ModelVisual>(e, {.model = model});
    reg.add<Tint>(e, {teamTint(0)});
    reg.add<cb::Team>(e, {.id = 0});
    reg.add<cb::Health>(e, {.value = k.health, .max = k.health});
    reg.add<cb::Hurtbox>(e, {.radius = std::max(k.size.x, k.size.z) * 0.5f, .height = k.size.y});
    const int tag = kTagBase + static_cast<int>(e);
    const glm::vec3 half(k.size.x * 0.5f, 0.0f, k.size.z * 0.5f);
    scene.world.collision.addBox({at - half, at + half + glm::vec3(0.0f, k.size.y, 0.0f)}, tag);
    reg.add<Building>(e, {.kind = k.name, .size = k.size, .colliderTag = tag});
    if (std::string_view(k.name) == "spawner") reg.add<Spawner>(e); // its props from the level entry (spawner.h)
    if (std::string_view(k.name) == "turret") reg.add<TurretGun>(e); // turret.h
    return e;
}

// Inside a living building's box on the ground (a small margin: a mob's body is 0.1 m round).
bool insideBuilding(Scene& scene, const glm::vec3& p) {
    bool inside = false;
    scene.registry.each<Building, cb::Health>([&](EntityId e, Building&, cb::Health& h) {
        if (!inside && !h.dead && buildingDistance(scene, e, p) < 0.1f) inside = true;
    });
    return inside;
}
} // namespace

void registerBuildings(Scene& scene, Occupancy& occ) {
    Scene* s = &scene;
    scene.prefabs.names = []() -> const std::vector<std::string_view>& { return kindNames(); };
    scene.prefabs.spawn = [s](std::string_view kind, const glm::vec3& at, float yawDeg) {
        const Kind* k = kindOf(kind);
        return k ? spawnBuilding(*s, *k, at, yawDeg) : kNoEntity;
    };
    scene.prefabs.group = [](std::string_view kind) { return kindOf(kind) ? std::string_view("Buildings") : std::string_view(); };
    scene.prefabs.params = [prev = std::move(scene.prefabs.params)](std::string_view kind) -> std::span<const ParamSpec> {
        if (kindOf(kind)) return kBuildingParams;
        return prev ? prev(kind) : std::span<const ParamSpec>();
    };
    // Its side from the level entry ("team", or the source's props.team_id): the team and its colour.
    scene.levelHooks.entityParams = [prev = std::move(scene.levelHooks.entityParams)](Scene& sc, EntityId e, const nlohmann::json& entry, int index) {
        if (prev) prev(sc, e, entry, index);
        if (!sc.registry.has<Building>(e)) return;
        const int team = teamOf(entry);
        sc.registry.get<cb::Team>(e)->id = team;
        sc.registry.get<Tint>(e)->color = teamTint(team);
    };
    // A building's death: its box goes (the combat module destroys the entity after).
    cb::onDeath([](Scene& sc, const cb::Hit& h) {
        if (Building* b = sc.registry.get<Building>(h.target)) {
            log::info("squadfare: {} (team {}) destroyed", b->kind, sc.registry.get<cb::Team>(h.target)->id);
            if (b->colliderTag) sc.world.collision.removeTagged(b->colliderTag);
            b->colliderTag = 0;
        }
    });
    // Mobs walk round buildings: a step into one is a step into a wall.
    occ.blockedHook = [s, prev = std::move(occ.blockedHook)](const glm::vec3& from, const glm::vec3& to) {
        return (prev && prev(from, to)) || insideBuilding(*s, to);
    };
    console().addCommand("sf_building", "sf_building <kind> <x> <z> [team] [health]: a building on the ground (command, spawner, turret, generator)",
                         [s, &occ](const Console::Args& a, std::string& out) {
                             const Kind* k = a.size() > 3 ? kindOf(a[1]) : nullptr;
                             if (!k) return void(out += "usage: sf_building <command|spawner|turret|generator> <x> <z> [team]\n");
                             const float x = std::stof(a[2]), z = std::stof(a[3]);
                             const int team = a.size() > 4 ? std::stoi(a[4]) : 0;
                             const EntityId e = placeBuilding(*s, k->name, {x, occ.ground.heightAt(x, z), z}, team);
                             if (a.size() > 5) s->registry.get<cb::Health>(e)->value = std::stoi(a[5]);
                             out +=std::format("{} {} (team {})\n", k->name, e, team);
                         });
    const auto count = [s] {
        double n = 0;
        s->registry.each<Building>([&](EntityId, Building&) { ++n; });
        return n;
    };
    watch("sf_buildings", count, "Squadfare: buildings standing");
    watch("sf_team1_damage", [s] {
        double lost = 0;
        s->registry.each<Building, cb::Team, cb::Health>([&](EntityId, Building&, cb::Team& t, cb::Health& h) {
            if (t.id == 1) lost += h.max - h.value;
        });
        return lost;
    }, "Squadfare: health the allied (team 1) buildings standing have lost");
    for (int team : {1, 2}) {
        watch(std::format("sf_command_hp_{}", team), [s, team] {
            const cb::Health* h = s->registry.get<cb::Health>(findBuilding(*s, "command", team));
            return h ? static_cast<double>(h->value) : 0.0;
        }, std::format("Squadfare: team {}'s Command health (0 when gone)", team));
    }
}

EntityId placeBuilding(Scene& scene, std::string_view kind, const glm::vec3& at, int team) {
    const Kind* k = kindOf(kind);
    if (!k) return kNoEntity;
    const EntityId e = spawnBuilding(scene, *k, at, 0.0f);
    scene.registry.get<cb::Team>(e)->id = team;
    scene.registry.get<Tint>(e)->color = teamTint(team);
    return e;
}

glm::vec3 buildingSize(std::string_view kind) {
    const Kind* k = kindOf(kind);
    return k ? k->size : glm::vec3(0.0f);
}

int buildingCost(std::string_view kind) {
    const Kind* k = kindOf(kind);
    return k ? k->cost : 0;
}

glm::vec3 buildingTint(int team) { return teamTint(team); }

float buildingDistance(const Scene& scene, EntityId building, const glm::vec3& p) {
    const Building* b = scene.registry.get<Building>(building);
    const Transform* t = scene.registry.get<Transform>(building);
    if (!b || !t) return 1e9f;
    const glm::vec2 d = glm::max(glm::abs(glm::vec2(p.x - t->position.x, p.z - t->position.z)) - glm::vec2(b->size.x, b->size.z) * 0.5f, glm::vec2(0.0f));
    return std::sqrt(d.x * d.x + d.y * d.y);
}

float targetDistance(const Scene& scene, EntityId target, const glm::vec3& p) {
    if (scene.registry.has<Building>(target)) return buildingDistance(scene, target, p);
    const Transform* t = scene.registry.get<Transform>(target);
    return t ? std::hypot(t->position.x - p.x, t->position.z - p.z) : 1e9f;
}

EntityId findBuilding(const Scene& scene, const std::string& kind, int team) {
    EntityId found = kNoEntity;
    const_cast<Registry&>(scene.registry).each<Building, cb::Team, cb::Health>([&](EntityId e, Building& b, cb::Team& t, cb::Health& h) {
        if (!found && b.kind == kind && t.id == team && !h.dead) found = e;
    });
    return found;
}

} // namespace squadfare
