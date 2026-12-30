#include "buildings/team_assets.h"

#include "buildings/building.h"
#include "buildings/economy.h"
#include "common/death.h"
#include "common/team.h"

#include <dangine/combat/damage.h>
#include <dangine/combat/team.h>
#include <dangine/console.h>

#include <format>

namespace squadfare {

using namespace dangine;
namespace cb = dangine::combat;

TeamAssets teamAssets(const Scene& scene, int team) {
    TeamAssets a{.team = team, .gems = teamGems(team), .power = teamPower(scene, team)};
    Registry& reg = const_cast<Registry&>(scene.registry);
    reg.each<Building, cb::Team>([&](EntityId e, Building& b, cb::Team& t) {
        if (t.id != team) return;
        const cb::Health* h = reg.get<cb::Health>(e);
        if (h && h->dead) {
            if (reg.has<Wreckable>(e)) a.down[b.kind].push_back(e); // the rest are on their way out
            return;
        }
        a.standing[b.kind].push_back(e);
        if (h && h->value < h->max) a.damaged.push_back(e);
    });
    return a;
}

void registerTeamAssets(Scene& scene) {
    Scene* s = &scene;
    console().addCommand("sf_assets", "sf_assets [team=1]: a team's gems, power and buildings (standing, down, damaged)",
                         [s](const Console::Args& a, std::string& out) {
                             const TeamAssets t = teamAssets(*s, a.size() > 1 ? std::stoi(a[1]) : kPlayerTeam);
                             out += std::format("team {}: {} gems, power {} / {}{}\n", t.team, t.gems, t.power.used, t.power.produced, t.power.low() ? " (low)" : "");
                             for (const auto& [kind, list] : t.standing) out += std::format("  {} x{}\n", kind, list.size());
                             for (const auto& [kind, list] : t.down) out += std::format("  {} x{} DOWN\n", kind, list.size());
                             if (!t.damaged.empty()) out += std::format("  {} damaged\n", t.damaged.size());
                         });
}

} // namespace squadfare
