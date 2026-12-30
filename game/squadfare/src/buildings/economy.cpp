#include "buildings/economy.h"
#include "common/team.h"
#include "items/inventory.h"

#include <dangine/console.h>
#include <dangine/cvar.h>
#include <dangine/devtools.h>

#include <array>
#include <format>
#include <string>

namespace squadfare {

using namespace dangine;

namespace {
std::array<int, 3> gGems{}; // per team: 0 none, 1 allies, 2 enemies
CVar* gStartGems = nullptr;
Scene* gScene = nullptr;

void resetGems() {
    const int start = gStartGems ? gStartGems->asInt() : 0;
    gGems = {0, start, start};
}
bool validTeam(int team) { return team >= 0 && team < static_cast<int>(gGems.size()); }
} // namespace

void registerEconomy(Scene& scene) {
    gScene = &scene;
    gStartGems = cvars().add("sf_start_gems", "10", "Squadfare: gems each team starts a level with");
    resetGems();
    scene.levelHooks.clearing = [prev = std::move(scene.levelHooks.clearing)](Scene& s) {
        if (prev) prev(s);
        resetGems();
    };
    console().addCommand("sf_gems", "sf_gems <amount> [team=1]: set a team's gems",
                         [](const Console::Args& a, std::string& out) {
                             if (a.size() < 2) return void(out += std::format("gems {} / {}\n", gGems[1], gGems[2]));
                             const int team = a.size() > 2 ? std::stoi(a[2]) : kPlayerTeam;
                             if (!validTeam(team)) return void(out += "no such team\n");
                             gGems[team] = std::stoi(a[1]);
                             out += std::format("team {} gems {}\n", team, gGems[team]);
                         });
    watch("sf_gems", [] { return static_cast<double>(gGems[kPlayerTeam]); }, "Squadfare: the player's team's gems");
    watch("sf_coins", [] {
        const Inventory* inv = gScene ? gScene->registry.get<Inventory>(gScene->playerEntity) : nullptr;
        return static_cast<double>(inv ? inv->get("coin") : 0);
    }, "Squadfare: the player's own coins");
}

int teamGems(int team) { return validTeam(team) ? gGems[team] : 0; }

void addGems(int team, int amount) {
    if (validTeam(team)) gGems[team] += amount;
}

bool spendGems(int team, int amount) {
    if (!validTeam(team) || gGems[team] < amount) return false;
    gGems[team] -= amount;
    return true;
}

} // namespace squadfare
