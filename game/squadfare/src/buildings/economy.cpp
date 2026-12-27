#include "buildings/economy.h"
#include "common/team.h"

#include <dangine/combat/team.h>
#include <dangine/console.h>
#include <dangine/cvar.h>
#include <dangine/devtools.h>
#include <dangine/loot/pickup.h>

#include <array>
#include <format>
#include <string>

namespace squadfare {

using namespace dangine;
namespace cb = dangine::combat;
namespace lt = dangine::loot;

namespace {
std::array<int, 3> gGold{}; // per team: 0 none, 1 allies, 2 enemies
CVar* gStartGold = nullptr;

void resetGold() {
    const int start = gStartGold ? gStartGold->asInt() : 0;
    gGold = {0, start, start};
}
bool validTeam(int team) { return team >= 0 && team < static_cast<int>(gGold.size()); }
} // namespace

void registerEconomy(Scene& scene) {
    gStartGold = cvars().add("sf_start_gold", "10", "Squadfare: gold each team starts a level with");
    resetGold();
    scene.levelHooks.clearing = [prev = std::move(scene.levelHooks.clearing)](Scene& s) {
        if (prev) prev(s);
        resetGold();
    };
    lt::onCollected([](Scene& s, EntityId collector, const std::string& item, int count) {
        if (item != "coin") return;
        const cb::Team* t = s.registry.get<cb::Team>(collector);
        addGold(t ? t->id : kPlayerTeam, count);
    });
    console().addCommand("sf_gold", "sf_gold <amount> [team=1]: set a team's gold",
                         [](const Console::Args& a, std::string& out) {
                             if (a.size() < 2) return void(out += std::format("gold {} / {}\n", gGold[1], gGold[2]));
                             const int team = a.size() > 2 ? std::stoi(a[2]) : kPlayerTeam;
                             if (!validTeam(team)) return void(out += "no such team\n");
                             gGold[team] = std::stoi(a[1]);
                             out += std::format("team {} gold {}\n", team, gGold[team]);
                         });
    watch("sf_gold", [] { return static_cast<double>(gGold[kPlayerTeam]); }, "Squadfare: the player's team's gold");
}

int teamGold(int team) { return validTeam(team) ? gGold[team] : 0; }

void addGold(int team, int amount) {
    if (validTeam(team)) gGold[team] += amount;
}

bool spendGold(int team, int amount) {
    if (!validTeam(team) || gGold[team] < amount) return false;
    gGold[team] -= amount;
    return true;
}

} // namespace squadfare
