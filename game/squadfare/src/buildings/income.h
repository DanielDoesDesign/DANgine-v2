#pragma once
// Buildings that pay their team gems over time (buildings.csv income, income_every): the gem
// extractor (docs/design/ECONOMY.md), 0.5 x 0.5 m, placed by a gem deposit, pays 5 gems every 5 seconds while it stands. A building of team 0 (no side)
// pays no one. Not in the source (its economy only had coins and base deposits): a Squadfare addition.
#include <dangine/scene.h>

namespace squadfare {

// On a building whose kind pays (spawnBuilding adds it): how much, how often, and the time since it last paid.
struct Income {
    int amount = 0;
    float every = 0.0f; // seconds
    float timer = 0.0f;
};

// Watches sf_income_buildings (paying buildings standing) and sf_income_paid (gems paid so far).
void registerIncome();
// Each tick: every standing paying building of a team pays it once its time comes round.
void incomeSystem(dangine::Scene& scene, float dt);

} // namespace squadfare
