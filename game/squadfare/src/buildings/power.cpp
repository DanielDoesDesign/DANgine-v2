#include "buildings/power.h"
#include "buildings/building.h"
#include "common/team.h"

#include <dangine/combat/damage.h>
#include <dangine/combat/team.h>
#include <dangine/console.h>
#include <dangine/devtools.h>

#include <array>
#include <format>
#include <string>

namespace squadfare {

using namespace dangine;
namespace cb = dangine::combat;

namespace {
std::array<bool, 3> gLow{}; // per team at the last powerSystem tick: 0 none, 1 allies, 2 enemies
bool gActive = false;       // a match: power counts
} // namespace

PowerLevel teamPower(const Scene& scene, int team) {
    PowerLevel p;
    const_cast<Registry&>(scene.registry).each<Building, cb::Team>([&](EntityId e, Building& b, cb::Team& t) {
        if (t.id != team) return;
        if (const cb::Health* h = scene.registry.get<cb::Health>(e); h && h->dead) return; // gone, or a wreck
        const int power = buildingPower(b.kind);
        if (power > 0) p.produced += power;
        else p.used -= power;
    });
    return p;
}

bool powerActive() { return gActive; }

void powerSystem(const Scene& scene, bool active) {
    gActive = active;
    if (!active) return void(gLow = {}); // free play: everything works
    for (int team = 1; team < static_cast<int>(gLow.size()); ++team) gLow[team] = teamPower(scene, team).low();
}

bool powered(const Scene& scene, EntityId building) {
    const Building* b = scene.registry.get<Building>(building);
    const cb::Team* t = scene.registry.get<cb::Team>(building);
    if (!gActive || !b || !t || t->id <= 0 || t->id >= static_cast<int>(gLow.size()) || buildingPower(b->kind) >= 0) return true;
    return !gLow[t->id];
}

void registerPower(Scene& scene) {
    gLow = {};
    gActive = false;
    Scene* s = &scene;
    console().addCommand("sf_power", "sf_power [team=1]: a team's power level (used / produced; low when used is above produced)",
                         [s](const Console::Args& a, std::string& out) {
                             const int team = a.size() > 1 ? std::stoi(a[1]) : kPlayerTeam;
                             const PowerLevel p = teamPower(*s, team);
                             out += std::format("team {} power {} / {}{}\n", team, p.used, p.produced, p.low() ? " (low)" : "");
                         });
    watch("sf_power_produced", [s] { return static_cast<double>(teamPower(*s, kPlayerTeam).produced); }, "Squadfare: power the player's team produces");
    watch("sf_power_low", [] { return gLow[kPlayerTeam] ? 1.0 : 0.0; }, "Squadfare: 1 while the player's team is on low power");
    watch("sf_power_used", [s] { return static_cast<double>(teamPower(*s, kPlayerTeam).used); }, "Squadfare: power the player's team uses");
}

} // namespace squadfare
