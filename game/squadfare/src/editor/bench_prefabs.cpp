#include "editor/bench_prefabs.h"

#include "agents/agent_factory.h"
#include "agents/archetypes.h"
#include "agents/movement/move_rules.h"
#include "agents/player_archetypes.h"
#include "agents/visual/agent_visual.h"
#include "buildings/building.h"
#include "common/team.h"
#include "gameplay_elements/gun_pickup.h"
#include "gameplay_elements/props.h"
#include "guns/gun.h"
#include "vehicles/bike.h"

#include <dangine/assets.h>
#include <dangine/components.h>
#include <dangine/cvar.h>
#include <dangine/data_tables.h>
#include <dangine/editor/entity_tab.h>
#include <dangine/occupancy/occupancy.h>
#include <dangine/prefab_files.h>
#include <dangine/prefabs.h>
#include <dangine/scene.h>

#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace squadfare {

using namespace dangine;

namespace {

constexpr std::uint32_t kBenchSeed = 1; // a mob's on the bench: the game's own seeds are not drawn from

const GunSpec* gunOf(std::string_view id) {
    for (const GunSpec& g : gunSpecs())
        if (g.id == id) return &g;
    return nullptr;
}

// An agent as the game's own factory makes it, at the bench's middle.
EntityId buildAgent(Scene& bench, std::string_view kind, const glm::vec3& at) {
    if (kind == "player") {
        MoveRules rules;
        std::string error;
        loadMoveRules("agent", rules, error);
        const CVar* look = cvars().find("sf_visual");
        return spawnPlayerAgent(bench, rules, findPlayerArchetype(""), kPlayerTeam, look ? look->value : "", at).id();
    }
    const MobArchetype* m = findMobArchetype(std::string(kind));
    if (!m) return kNoEntity;
    static Occupancy occ; // a small grid of the bench's own: a mob claims a cell
    occ.reset({-4.0f, -4.0f}, {4.0f, 4.0f});
    const EntityId e = spawnMob(bench, occ, *m, {at.x, at.z}, {.seed = kBenchSeed});
    if (Transform* t = bench.registry.get<Transform>(e)) t->position = at; // not its cell's middle
    if (PrevPose* p = bench.registry.get<PrevPose>(e)) p->position = at;
    return e;
}

// A gun as the game has it today: its model at its scale, and nothing else. Its numbers (damage,
// projectile, grip, muzzle) are in guns.csv and its gun file, not in components.
EntityId buildGun(Scene& bench, const GunSpec& gun, const glm::vec3& at, float yawDeg) {
    Registry& reg = bench.registry;
    const EntityId e = reg.create();
    reg.add<Name>(e, {gun.id});
    reg.add<Transform>(e, {.position = at, .yawDeg = yawDeg, .scale = glm::vec3(gun.scale)});
    const ModelAsset* m = bench.renderer && !gun.model.empty() ? bench.assets.model(*bench.renderer, gun.model) : nullptr;
    if (m) reg.add<ModelVisual>(e, {.model = m, .lift = -m->obj.boundsMin.y * gun.scale}); // standing on the grid
    return e;
}

// The player, the mobs and the guns: not prefabs in a level (the game makes them through its own
// functions), so named here, for the bench only.
void addAgentsAndGuns(Scene& bench) {
    Scene* s = &bench;
    PrefabRegistry& p = bench.prefabs;
    p.names = [prev = std::move(p.names)]() -> const std::vector<std::string_view>& {
        static std::vector<std::string_view> all;
        all = prev ? prev() : std::vector<std::string_view>{};
        all.push_back("player");
        for (const MobArchetype& m : mobArchetypes()) all.push_back(m.id);
        for (const GunSpec& g : gunSpecs()) all.push_back(g.id);
        return all;
    };
    p.spawn = [s, prev = std::move(p.spawn)](std::string_view kind, const glm::vec3& at, float yawDeg) {
        if (const GunSpec* g = gunOf(kind)) return buildGun(*s, *g, at, yawDeg);
        if (const EntityId e = buildAgent(*s, kind, at); e != kNoEntity) return e;
        return prev ? prev(kind, at, yawDeg) : kNoEntity;
    };
    p.group = [prev = std::move(p.group)](std::string_view kind) {
        if (kind == "player" || findMobArchetype(std::string(kind))) return std::string_view("Agents");
        if (gunOf(kind)) return std::string_view("Guns");
        return prev ? prev(kind) : std::string_view();
    };
}

// What draws an agent: dressed in its look, animated, facing the camera. Nothing of the game runs.
void drawLooks(Scene& bench, float dt, const Camera& camera) {
    agentVisualSystem(bench, dt, camera);
}

void addPrefabs(Scene& bench) {
    registerBuildingPrefabs(bench); // first: it starts the list
    registerProps(bench);
    registerBikes(bench);
    registerGunPickups(bench);
    addAgentsAndGuns(bench);
}

// The files a kind is made from: its tooltip and its right-click menu.
std::vector<PrefabFile> filesOf(std::string_view kind) {
    const std::string id(kind), data = "game/squadfare/assets/data/", agents = "game/squadfare/assets/agents/", src = "game/squadfare/src/";
    const auto inTable = [&](const char* table) {
        const DataTable* t = dataTable(table);
        return t && t->findRow(id) >= 0;
    };
    const PrefabFile shared{"shared JSON", agents + "agent.json", "", "what every agent shares"};
    if (const std::string file = prefabFilePath(kind); !file.empty()) {
        std::vector<PrefabFile> files{{"JSON", "game/squadfare/assets/" + file, "", "its components and their values"}};
        if (inTable("buildings"))
            files.insert(files.end(), {{"shapes", src + "buildings/building_parts.cpp", "", "what it looks like, for a kind with no model"},
                                       {"code", src + "buildings/building.cpp", "void finishBuilding(", "adds its collision box and its look"}});
        return files;
    }
    if (inTable("props"))
        return {{"CSV", data + "props.csv", id + ",", "its row: model and scale"}, {"Recipe", src + "gameplay_elements/props.cpp", "EntityId spawnProp(", "adds its components"}};
    if (kind == "player") {
        const PlayerArchetype* a = findPlayerArchetype("");
        std::vector<PrefabFile> files;
        if (a) files.push_back({"JSON", agents + a->id + ".json", "", "its values"});
        files.push_back(shared);
        files.push_back({"Recipe", src + "agents/agent_factory.cpp", "Agent spawnPlayerAgent(", "adds its components"});
        return files;
    }
    if (findMobArchetype(id))
        return {{"JSON", agents + id + ".json", "", "its values"}, shared, {"Recipe", src + "agents/agent_factory.cpp", "EntityId spawnMob(", "adds its components"}};
    if (gunOf(kind))
        return {{"JSON", "game/squadfare/assets/guns/" + id + ".json", "", "its model and size, which reach components; its grip, muzzle and aim are read straight from the file"},
                {"CSV", data + "guns.csv", id + ",", "its row: damage, cost, fire rate. Read straight from the table, not in components"},
                {"Recipe", src + "editor/bench_prefabs.cpp", "EntityId buildGun(", "shows its model here: no gun is an entity in the game yet"}};
    if (kind == "bike") return {{"Recipe", src + "vehicles/bike.cpp", "void registerBikes(", "adds its components; its values are in it"}};
    if (kind == "gun_pickup")
        return {{"CSV", data + "guns.csv", "", "the gun it holds"}, {"Recipe", src + "gameplay_elements/gun_pickup.cpp", "void registerGunPickups(", "adds its components"}};
    return {}; // the engine's own
}

void addComponentHelp() {
    const std::pair<const char*, const char*> kHelp[] = {
        {"Building", "Says it is a building: the size of its box, its cost, where it may be placed, the power it makes or uses."},
        {"BuildingVisual", "The models it swaps between as it takes damage."},
        {"BuildingPivot", "The part of a building that turns (a turret's head)."},
        {"TeamPart", "A marker: this part is painted in its team's colour."},
        {"HealthBar", "The bar drawn over it, and how high it floats."},
        {"Spawner", "Makes waves of mobs: how often, how hard, which kind."},
        {"TurretGun", "A turret's gun: how far it sees and how often it fires."},
        {"Income", "Pays its team coins every few seconds."},
        {"Upgradable", "Can be upgraded from its menu: its level now."},
        {"Carryable", "The player can pick it up and carry it."},
        {"Wreckable", "At no health it stays as a wreck that can be repaired, instead of vanishing."},
        {"Mover", "Its walking, running and dodging: what it is doing now and its movement numbers."},
        {"Stamina", "What running, dodging and melee use up, and how fast it comes back."},
        {"Jetpack", "Its jetpack: push, fuel and how fast that burns and refills."},
        {"MeleeAttack", "Its blow up close: damage, reach, knockback, time between blows."},
        {"MeleeEnemyTuning", "How a zombie behaves: how far it notices you, how it circles, when it rushes."},
        {"GunController", "The guns it carries and the one in hand. The guns themselves are not components: it looks them up by name."},
        {"AimController", "Where it is aiming now."},
        {"Inventory", "The ammo, coins and other things it carries."},
        {"Respawn", "How it comes back after dying: how long, how."},
        {"AgentLife", "Whether it is alive, dead or coming back now."},
        {"LootDrop", "What it drops when it dies (a row of loot.csv)."},
        {"VisualConfig", "Which look it should have: three pieces, one sheet, or a model."},
        {"ShownVisual", "Which look is on it now, so a change can be noticed."},
        {"PartVisual", "A marker: its look is made of pieces (legs and a torso)."},
        {"Torso", "Links the legs to the torso sprite, a child entity that can aim up and down."},
        {"ProtoMesh", "A stand-in model shown in place of its sprite sheet."},
        {"GunPickup", "A gun lying on the floor: which one. Walking over it gives it to the player."},
    };
    for (const auto& [name, text] : kHelp) setComponentHelp(name, text);
}

// The kinds whose tweaks nothing in the game reads yet.
std::string noKeep(std::string_view kind) {
    if (kind == "player") return "The game does not apply kept values to the player yet: change assets/agents (the Agents tab)";
    if (gunOf(kind)) return "No gun in the game is an entity of this kind yet, so nothing would use it: change its files (the Weapons tab)";
    return "";
}

} // namespace

void registerBenchPrefabs() {
    addComponentHelp();
    setBenchPrefabs({.add = addPrefabs, .update = drawLooks, .files = filesOf, .noKeep = noKeep});
}

} // namespace squadfare
