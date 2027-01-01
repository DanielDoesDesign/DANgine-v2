#include "buildings/actions.h"

#include "buildings/building.h"
#include "buildings/economy.h"
#include "buildings/power.h"
#include "buildings/upgradable.h"
#include "common/logging.h"
#include "items/inventory.h"
#include "ui/ui_tuning.h"

#include <dangine/combat/damage.h>
#include <dangine/combat/team.h>
#include <dangine/components.h>
#include <dangine/console.h>
#include <dangine/data_tables.h>
#include <dangine/math.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <format>

namespace squadfare {

using namespace dangine;
namespace cb = dangine::combat;

namespace {
constexpr float kReach = 6.0f; // metres from the actor's feet to the spot
constexpr float kFlat = 0.05f; // the footprint's corners within this of its centre's height
constexpr float kOcc = 0.5f;   // WorldData.OCC_SCALE 2: the occupancy cells a building snaps to

// The footprint's half size on the ground: its occupancy cells, else its box.
glm::vec2 footprintHalf(std::string_view kind) {
    const int cells = buildingFootprint(kind);
    return cells > 0 ? glm::vec2(static_cast<float>(cells) * kOcc * 0.5f) : math::flat(buildingSize(kind)) * 0.5f;
}

int teamOf(const Scene& scene, EntityId e) {
    const cb::Team* t = scene.registry.get<cb::Team>(e);
    return t ? t->id : 0;
}

glm::vec3 feetOf(const Scene& scene, EntityId e) {
    const Transform* t = scene.registry.get<Transform>(e);
    return t ? t->position : glm::vec3(1e9f);
}

int coinsOf(const Scene& scene, EntityId e) {
    const Inventory* inv = scene.registry.get<Inventory>(e);
    return inv ? inv->get("coin") : 0;
}

// The action's own condition (building_menus.csv's built-ins), "" when it holds.
std::string actionCondition(const Scene& scene, EntityId building, std::string_view action) {
    if (action == "upgrade") return canUpgrade(scene, building) ? "" : "at the top level";
    if (action == "repair") {
        const cb::Health* h = scene.registry.get<cb::Health>(building);
        if (!h || h->dead) return "destroyed";
        return h->value < h->max ? "" : "not damaged";
    }
    return "";
}

// "player" or an entity id.
EntityId agentArg(const Scene& scene, const std::string& a) { return a == "player" ? scene.playerEntity : static_cast<EntityId>(std::strtoul(a.c_str(), nullptr, 10)); }
} // namespace

float buildReach() { return kReach; }

glm::vec3 buildSpot(const Occupancy& occ, float x, float z) {
    // G_GhostPlacer: the occupancy cell's centre, at the height of the tile's centre (get_center_height).
    const glm::vec2 p = math::snapToCell({x, z}, kOcc, occ.ground.min);
    const glm::vec2 tile = math::snapToCell(p, 1.0f, occ.ground.min); // tiles are 1 m from the level's corner
    return math::unflat(p, occ.ground.heightAt(tile.x, tile.y));
}

std::string whyNotBuild(const Scene& scene, const Occupancy& occ, EntityId actor, std::string_view kind, const glm::vec3& spot, bool free) {
    if (buildingSize(kind) == glm::vec3(0.0f)) return "no such building";
    if (math::flatDistance(spot, feetOf(scene, actor)) > kReach) return "too far";
    return whyNotBuildAt(scene, occ, teamOf(scene, actor), kind, spot, free);
}

std::string whyNotBuildAt(const Scene& scene, const Occupancy& occ, int team, std::string_view kind, const glm::vec3& spot, bool free) {
    if (buildingSize(kind) == glm::vec3(0.0f)) return "no such building";
    const glm::vec2 half = footprintHalf(kind);
    const math::Rect2 area = math::Rect2::centred(math::flat(spot), half);
    const ProbedGround& g = occ.ground;
    if (g.bounded() && !area.inside({g.min, g.max})) return "outside the level";
    if (buildingRequiresFlat(kind))
        for (const glm::vec2 c : {glm::vec2(-1, -1), glm::vec2(1, -1), glm::vec2(-1, 1), glm::vec2(1, 1)}) {
            const glm::vec2 p = area.centre() + c * (half - 0.05f);
            if (std::abs(g.heightAt(p.x, p.y) - spot.y) > kFlat) return "not flat";
        }
    std::string why;
    const_cast<Registry&>(scene.registry).each<cb::Hurtbox, Transform>([&](EntityId e, cb::Hurtbox& hb, Transform& t) {
        if (!why.empty()) return;
        if (const Building* b = scene.registry.get<Building>(e)) { // box against box
            if (footprintOf(*b, t.position).overlaps(area)) why = "a building is there";
        } else if (math::Rect2::centred(math::flat(t.position), glm::vec2(hb.radius)).overlaps(area)) {
            why = "someone is there";
        }
    });
    if (!why.empty()) return why;
    if (std::string near = whyNotNear(scene, kind, spot); !near.empty()) return near; // the extractor: by a gem deposit
    if (!free && teamGems(team) < buildingCost(kind)) return "not enough gems";
    return "";
}

EntityId build(Scene& scene, const Occupancy& occ, EntityId actor, std::string_view kind, const glm::vec3& spot, std::string* why, bool free,
               std::optional<int> forTeam) {
    std::string no = whyNotBuild(scene, occ, actor, kind, spot, free);
    if (!no.empty()) {
        if (why) *why = std::move(no);
        return kNoEntity;
    }
    const int team = forTeam ? *forTeam : teamOf(scene, actor);
    if (!free) spendGems(team, buildingCost(kind));
    const EntityId e = placeBuilding(scene, kind, spot, team);
    kInteractionsLog.at(e).info("{} built {} for team {}", actor, kind, team);
    return e;
}

std::vector<MenuAction> menuActions(std::string_view kind) {
    std::vector<MenuAction> out;
    if (const DataTable* t = dataTable("building_menus"))
        for (int r = 0; r < t->rowCount(); ++r)
            if (t->getString(r, "kind") == kind) out.push_back({t->getString(r, "label"), t->getString(r, "action"), t->getInt(r, "cost")});
    return out;
}

std::string whyNotUse(const Scene& scene, EntityId actor, EntityId building, std::string_view action) {
    const Building* b = scene.registry.get<Building>(building);
    const Transform* bt = scene.registry.get<Transform>(building);
    if (!b || !bt) return "no building";
    const std::vector<MenuAction> actions = menuActions(b->kind);
    const auto it = std::find_if(actions.begin(), actions.end(), [&](const MenuAction& m) { return m.action == action; });
    if (it == actions.end()) return std::format("{} has no {}", b->kind, action);
    const glm::vec3 feet = feetOf(scene, actor);
    const float gap = std::max(0.0f, math::flatDistance(feet, bt->position) - std::max(b->size.x, b->size.z) * 0.5f); // from its box's side
    if (gap > uiTuning("building_menu_radius", 1.5f)) return "too far";
    if (action != "repair" && !powered(scene, building)) return "low power"; // buildings/power.h
    if (std::string no = actionCondition(scene, building, action); !no.empty()) return no;
    if (coinsOf(scene, actor) < it->cost) return "not enough coins";
    return "";
}

bool use(Scene& scene, EntityId actor, EntityId building, std::string_view action, std::string* why) {
    std::string no = whyNotUse(scene, actor, building, action);
    if (!no.empty()) {
        if (why) *why = std::move(no);
        return false;
    }
    const std::vector<MenuAction> actions = menuActions(scene.registry.get<Building>(building)->kind);
    const auto it = std::find_if(actions.begin(), actions.end(), [&](const MenuAction& m) { return m.action == action; });
    if (action == "upgrade") upgrade(scene, building);
    else if (action == "repair")
        if (cb::Health* h = scene.registry.get<cb::Health>(building)) h->value = h->max;
    if (it->cost > 0)
        if (Inventory* inv = scene.registry.get<Inventory>(actor)) inv->consume("coin", it->cost);
    kInteractionsLog.at(building).info("{}: {} by {}", scene.registry.get<Building>(building)->kind, action, actor);
    return true;
}

void registerActions(Scene& scene, const Occupancy& occ) {
    Scene* s = &scene;
    const Occupancy* o = &occ;
    console().addCommand("sf_build", "sf_build <agent|player> <kind> <x> <z>: the agent builds there as it would by hand (its reach, its team's gems)",
                         [s, o](const Console::Args& a, std::string& out) {
                             if (a.size() < 5) return void(out += "usage: sf_build <agent|player> <kind> <x> <z>\n");
                             const EntityId actor = agentArg(*s, a[1]);
                             std::string why;
                             const EntityId e = build(*s, *o, actor, a[2], buildSpot(*o, std::stof(a[3]), std::stof(a[4])), &why);
                             out += e != kNoEntity ? std::format("built {} ({})\n", a[2], e) : why + "\n";
                         });
    console().addCommand("sf_use", "sf_use <agent|player> <building> <action>: the agent uses a building's quick-menu action (upgrade, repair) as it would by hand",
                         [s](const Console::Args& a, std::string& out) {
                             if (a.size() < 4) return void(out += "usage: sf_use <agent|player> <building> <action>\n");
                             std::string why;
                             out += use(*s, agentArg(*s, a[1]), static_cast<EntityId>(std::strtoul(a[2].c_str(), nullptr, 10)), a[3], &why) ? "done\n" : why + "\n";
                         });
}

} // namespace squadfare
