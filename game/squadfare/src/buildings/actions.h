#pragma once
// The base's actions (docs/design/ECONOMY.md step 7): what an agent does to its team's base, under the
// same rules whoever acts: the player's UI (placement, the quick menu), an AI teammate's brain, later a
// command from the network (docs/design/INPUT.md: input -> commands -> these). Each takes the acting
// agent: its feet for reach, its team for gems and power, its own coins.
//
//   std::string why = whyNotBuild(scene, occ, agent, "gem_extractor", spot);   // "" when it may
//   if (why.empty()) build(scene, occ, agent, "gem_extractor", spot);          // spends the team's gems
//
// The console's sf_build <agent> <kind> <x> <z> and sf_use <agent> <building> <action> act for any agent
// ("player" or an entity id), so an AI's path can be tried by hand.
#include <dangine/occupancy/occupancy.h>
#include <dangine/scene.h>

#include <glm/vec3.hpp>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace squadfare {

// Metres from the actor's feet to where it builds (the slice's 6 m).
float buildReach();
// Where a building goes for the ground point (x, z): the occupancy cell's centre at its tile's height
// (G_GhostPlacer). Build at spots from here.
glm::vec3 buildSpot(const dangine::Occupancy& occ, float x, float z);
// Why `actor` may not build `kind` at `spot` ("" when it may): inside the level, in reach, flat when the
// kind wants it, clear of buildings and bodies, its near rule (the extractor by a gem deposit), and its
// team's gems (unless `free`: a carried building, already paid for).
std::string whyNotBuild(const dangine::Scene& scene, const dangine::Occupancy& occ, dangine::EntityId actor, std::string_view kind,
                        const glm::vec3& spot, bool free = false);
// The same without the actor's reach: whether `team` could build `kind` at `spot` once someone stands
// by it (an AI picking a spot before it walks there).
std::string whyNotBuildAt(const dangine::Scene& scene, const dangine::Occupancy& occ, int team, std::string_view kind,
                          const glm::vec3& spot, bool free = false);
// Builds it for the actor's team (or `forTeam`: a carried building keeps its own) when it may
// (spending the gems unless `free`); kNoEntity, and `why` filled, when it may not.
dangine::EntityId build(dangine::Scene& scene, const dangine::Occupancy& occ, dangine::EntityId actor, std::string_view kind,
                        const glm::vec3& spot, std::string* why = nullptr, bool free = false, std::optional<int> forTeam = std::nullopt);

// A building's quick-menu action (assets/data/building_menus.csv): "upgrade", "repair".
struct MenuAction {
    std::string label, action;
    int cost = 0; // the actor's own coins
};
// The actions a kind's quick menu offers, in the table's order.
std::vector<MenuAction> menuActions(std::string_view kind);
// Why `actor` may not use `action` on `building` ("" when it may): within reach of its side
// (building_menu_radius), its team's power (all but repair), the action's own condition, the actor's coins.
std::string whyNotUse(const dangine::Scene& scene, dangine::EntityId actor, dangine::EntityId building, std::string_view action);
// Does it when it may (spending the actor's coins); false, and `why` filled, when not.
bool use(dangine::Scene& scene, dangine::EntityId actor, dangine::EntityId building, std::string_view action, std::string* why = nullptr);

// Console sf_build and sf_use (they need the level's occupancy for building).
void registerActions(dangine::Scene& scene, const dangine::Occupancy& occ);

} // namespace squadfare
