#pragma once
// Training targets (the Gym's dummies): an enemy-cast figure with health, a hurtbox and a team,
// standing on the floor, that drops loot when killed. sf_target spawns one; watches read their health.
#include <dangine/registry.h>

#include <string>
#include <vector>

namespace dangine {
struct Scene;
}

namespace squadfare {

class TrainingTargets {
public:
    // The sf_target command and the sf_targets, sf_target_hp(_1..4) watches.
    void init(dangine::Scene& scene);
    void clear() { targets_.clear(); } // a level load took them
    // A target (enemy team 2 by default) standing on the floor at (x, z).
    dangine::EntityId spawn(dangine::Scene& scene, float x, float z, int health, int team, const std::string& loot);

private:
    dangine::Scene* scene_ = nullptr;
    std::vector<dangine::EntityId> targets_; // in spawn order
};

} // namespace squadfare
