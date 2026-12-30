#pragma once
// A team's assets at a glance (docs/design/ECONOMY.md step 7): what an AI teammate reads to decide what
// the base needs (no extractor yet, the generator is down, low power), and what the console shows. Read
// only: changes go through the actions (actions.h) and the economy (economy.h).
#include "buildings/power.h"

#include <dangine/scene.h>

#include <map>
#include <string>
#include <vector>

namespace squadfare {

struct TeamAssets {
    int team = 0;
    int gems = 0;
    PowerLevel power;
    std::map<std::string, std::vector<dangine::EntityId>> standing; // by kind: living buildings
    std::map<std::string, std::vector<dangine::EntityId>> down;     // by kind: wrecks to repair (common/death.h)
    std::vector<dangine::EntityId> damaged;                          // standing, below full health

    int count(const std::string& kind) const {
        const auto it = standing.find(kind);
        return it == standing.end() ? 0 : static_cast<int>(it->second.size());
    }
};

TeamAssets teamAssets(const dangine::Scene& scene, int team);

// Console sf_assets [team].
void registerTeamAssets(dangine::Scene& scene);

} // namespace squadfare
