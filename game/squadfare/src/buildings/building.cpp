#include "buildings/building.h"
#include "common/logging.h"

#include "data/reflection.h"
#include "buildings/building_parts.h"
#include "interaction/carry.h"
#include "buildings/spawner/spawner.h"
#include "buildings/building_visual.h"
#include "buildings/income.h"
#include "buildings/turret.h"
#include "interaction/interaction.h"
#include "ui/overlays/health_bars.h"

#include <dangine/console.h>
#include <dangine/combat/damage.h>
#include <dangine/combat/team.h>
#include <dangine/components.h>
#include <dangine/data_tables.h>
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

std::vector<std::string_view>& names() {
    static std::vector<std::string_view> n;
    return n;
}

// buildings.csv, kept in step with the table: a reflected field per column (data/reflection.cpp),
// the box from size_x/y/z and the four models by damage read here. The prefab names follow it.
const std::vector<BuildingKind>& kinds() {
    static std::vector<BuildingKind> all;
    static const bool tracked = [] {
        registerSquadfareReflection();
        onDataTableChanged("buildings", [](const DataTable& t) {
            all = readRows<BuildingKind>(t, [](BuildingKind& k, const DataTable& t, int row) {
                k.size = {t.getFloat(row, "size_x", 1.0f), t.getFloat(row, "size_y", 1.0f), t.getFloat(row, "size_z", 1.0f)};
                k.models = {t.getString(row, "model"), t.getString(row, "model_half_damaged"), t.getString(row, "model_quarter_damaged"),
                            t.getString(row, "model_destroyed")};
            });
            names().clear();
            for (const BuildingKind& k : all) names().emplace_back(k.name);
        });
        return true;
    }();
    (void)tracked;
    return all;
}

const BuildingKind* kindOf(std::string_view name) {
    for (const BuildingKind& k : kinds())
        if (name == k.name) return &k;
    return nullptr;
}

bool modelled(const BuildingKind& k) { return !k.models[0].empty(); }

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
    kinds();
    return names();
}

constexpr ParamSpec kBuildingParams[] = {
    {"team", ParamKind::Text, "0", "the side: 1 allies (the player's), 2 enemies, 0 none"},
};

EntityId spawnBuilding(Scene& scene, const BuildingKind& k, const glm::vec3& at, float yawDeg) {
    Registry& reg = scene.registry;
    const EntityId e = reg.create();
    reg.add<Name>(e, {k.name});
    if (modelled(k)) { // its model (building_visual.h swaps it by damage), untinted
        reg.add<Transform>(e, {.position = at, .yawDeg = yawDeg, .scale = glm::vec3(k.modelScale)});
        reg.add<ModelVisual>(e, {.model = scene.assets.model(*scene.renderer, k.models[0]), .lift = k.modelLift});
        // Its damaged states load later, slowly, in the background (buildingPreloadSystem).
        reg.add<BuildingVisual>(e, {.models = k.models, .shown = 0, .preloadIn = buildingPreloadDelay()});
        reg.add<Tint>(e, {glm::vec3(1.0f)});
    } else if (reg.add<Transform>(e, {.position = at, .yawDeg = yawDeg}); addBuildingParts(scene, e, k.name, teamTint(0))) {
        reg.add<Tint>(e, {teamTint(0)}); // its source scene's shapes (building_parts.h)
    } else { // the blockout box, scaled to the building and tinted by team
        reg.get<Transform>(e)->scale = k.size;
        if (const ModelAsset* model = scene.assets.model(*scene.renderer, "assets/models/box.obj")) reg.add<ModelVisual>(e, {.model = model});
        reg.add<Tint>(e, {teamTint(0)});
    }
    reg.add<cb::Team>(e, {.id = 0});
    if (k.health > 0) reg.add<cb::Health>(e, {.value = k.health, .max = k.health}); // 0: never initialised, so it takes no damage (resource_node.tscn)
    reg.add<cb::Hurtbox>(e, {.radius = std::max(k.size.x, k.size.z) * 0.5f, .height = k.size.y});
    const int tag = kTagBase + static_cast<int>(e);
    const glm::vec3 half(k.size.x * 0.5f, 0.0f, k.size.z * 0.5f);
    scene.world.collision.addBox({at - half, at + half + glm::vec3(0.0f, k.size.y, 0.0f)}, tag);
    reg.add<Building>(e, {.kind = k.name, .size = k.size, .colliderTag = tag});
    if (const auto style = healthBarStyle(k.healthBar)) reg.add<HealthBar>(e, {*style, k.healthBarLift});
    if (k.name == "spawner") reg.add<Spawner>(e); // its props from the level entry (spawner.h)
    if (k.income > 0 && k.incomeEvery > 0.0f) reg.add<Income>(e, {.amount = k.income, .every = k.incomeEvery}); // pays its team (income.h)
    // small_turret.tscn: the Muzzle 0.0108 m over the Pivot (1.154 m up) and 0.652 m out (turret.h).
    if (k.name == "small_turret") reg.add<TurretGun>(e, {.muzzleHeight = 1.1647737f, .muzzleReach = 0.65152586f});
    if (k.name == "inventory_station") // intStation.tscn's UI_Interact: a cylinder, the prompt at PromptOverlayPosition
        reg.add<Interactable>(e, {.prompt = "Inventory Station", .radius = 0.2553711f, .height = 1.1224365f,
                                  .centre = 1.4876626f - 0.92467546f, .promptLift = 1.3026239f, .action = "station"});
    if (k.name == "resource_node") reg.add<Carryable>(e, {.canReposition = true}); // resource_node.tscn's Carryable
    return e;
}

// Inside a living building's box on the ground (a small margin: a mob's body is 0.1 m round).
bool insideBuilding(Scene& scene, const glm::vec3& p) {
    bool inside = false;
    scene.registry.each<Building>([&](EntityId e, Building&) { // one without Health (a resource node) stands for good
        const cb::Health* h = scene.registry.get<cb::Health>(e);
        if (!inside && !(h && h->dead) && buildingDistance(scene, e, p) < 0.1f) inside = true;
    });
    return inside;
}
} // namespace

const std::vector<BuildingKind>& buildingKinds() { return kinds(); }

void registerBuildings(Scene& scene, Occupancy& occ) {
    Scene* s = &scene;
    scene.prefabs.names = []() -> const std::vector<std::string_view>& { return kindNames(); };
    scene.prefabs.spawn = [s](std::string_view kind, const glm::vec3& at, float yawDeg) {
        const BuildingKind* k = kindOf(kind);
        return k ? spawnBuilding(*s, *k, at, yawDeg) : kNoEntity;
    };
    // The editor's ghost and thumbnails: what spawnBuilding draws, untinted by team.
    scene.prefabs.look = [prev = std::move(scene.prefabs.look)](std::string_view kind) {
        const BuildingKind* k = kindOf(kind);
        if (!k) return prev ? prev(kind) : PrefabLook{};
        if (modelled(*k)) return PrefabLook{{{.kind = PrefabLook::Kind::Model, .path = k->models[0], .size = glm::vec3(k->modelScale), .lift = k->modelLift}}};
        if (PrefabLook parts = buildingPartsLook(kind, teamTint(0)); !parts.parts.empty()) return parts;
        return PrefabLook{{{.kind = PrefabLook::Kind::Model, .path = "assets/models/box.obj", .size = k->size, .colour = teamTint(0)}}};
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
        if (!sc.registry.has<BuildingVisual>(e)) sc.registry.get<Tint>(e)->color = teamTint(team);
        tintBuildingParts(sc, e, teamTint(team));
    };
    // A building's death: its box goes (the combat module destroys the entity after).
    cb::onDeath([](Scene& sc, const cb::Hit& h) {
        if (Building* b = sc.registry.get<Building>(h.target)) {
            kCombatLog.at(h.target).info("{} (team {}) destroyed", b->kind, sc.registry.get<cb::Team>(h.target)->id);
            if (b->colliderTag) sc.world.collision.removeTagged(b->colliderTag);
            b->colliderTag = 0;
        }
    });
    // Mobs walk round buildings: a step into one is a step into a wall.
    occ.blockedHook = [s, prev = std::move(occ.blockedHook)](const glm::vec3& from, const glm::vec3& to) {
        return (prev && prev(from, to)) || insideBuilding(*s, to);
    };
    console().addCommand("sf_building", "sf_building <kind> <x> <z> [team] [health]: a building on the ground (command, spawner, turret, small_turret, generator)",
                         [s, &occ](const Console::Args& a, std::string& out) {
                             const BuildingKind* k = a.size() > 3 ? kindOf(a[1]) : nullptr;
                             if (!k) return void(out += "usage: sf_building <command|spawner|turret|small_turret|generator> <x> <z> [team]\n");
                             const float x = std::stof(a[2]), z = std::stof(a[3]);
                             const int team = a.size() > 4 ? std::stoi(a[4]) : 0;
                             const EntityId e = placeBuilding(*s, k->name, {x, occ.ground.heightAt(x, z), z}, team);
                             if (a.size() > 5 && s->registry.has<cb::Health>(e)) s->registry.get<cb::Health>(e)->value = std::stoi(a[5]);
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
    const BuildingKind* k = kindOf(kind);
    if (!k) return kNoEntity;
    const EntityId e = spawnBuilding(scene, *k, at, 0.0f);
    scene.registry.get<cb::Team>(e)->id = team;
    if (!scene.registry.has<BuildingVisual>(e)) scene.registry.get<Tint>(e)->color = teamTint(team);
    tintBuildingParts(scene, e, teamTint(team));
    return e;
}

glm::vec3 buildingSize(std::string_view kind) {
    const BuildingKind* k = kindOf(kind);
    return k ? k->size : glm::vec3(0.0f);
}

int buildingCost(std::string_view kind) {
    const BuildingKind* k = kindOf(kind);
    return k ? k->cost : 0;
}

int buildingFootprint(std::string_view kind) {
    const BuildingKind* k = kindOf(kind);
    return k ? k->footprint : 0;
}

bool buildingRequiresFlat(std::string_view kind) {
    const BuildingKind* k = kindOf(kind);
    return !k || k->requiresFlat;
}

glm::vec3 buildingTint(int team) { return teamTint(team); }

float buildingDistance(const Scene& scene, EntityId building, const glm::vec3& p) {
    const Building* b = scene.registry.get<Building>(building);
    const Transform* t = scene.registry.get<Transform>(building);
    return b && t ? footprintOf(*b, t->position).distanceTo(math::flat(p)) : 1e9f;
}

math::Rect2 footprintOf(const Building& b, const glm::vec3& at) {
    return math::Rect2::centred(math::flat(at), math::flat(b.size) * 0.5f);
}

float targetDistance(const Scene& scene, EntityId target, const glm::vec3& p) {
    if (scene.registry.has<Building>(target)) return buildingDistance(scene, target, p);
    const Transform* t = scene.registry.get<Transform>(target);
    return t ? math::flatDistance(t->position, p) : 1e9f;
}

EntityId findBuilding(const Scene& scene, const std::string& kind, int team) {
    EntityId found = kNoEntity;
    const_cast<Registry&>(scene.registry).each<Building, cb::Team, cb::Health>([&](EntityId e, Building& b, cb::Team& t, cb::Health& h) {
        if (!found && b.kind == kind && t.id == team && !h.dead) found = e;
    });
    return found;
}

} // namespace squadfare
