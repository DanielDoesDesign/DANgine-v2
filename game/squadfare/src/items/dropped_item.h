#pragma once
// Dropped items (gameplay/items/dropped_item.gd): loot on the floor, a coloured dot the player picks
// up by walking near (the engine's loot module: its Collector bubble). What the player collected is
// counted here (coins: sf_coins), with a sparkle at the pickup.
#include <glm/vec3.hpp>

#include <map>
#include <string>

namespace dangine {
struct Scene;
}
namespace dangine::particles {
class ParticleSystem;
}

namespace squadfare {

class DroppedItems {
public:
    // Defines the "pickup" burst, subscribes to pickups; the sf_coins watch.
    void init(dangine::particles::ParticleSystem& particles);
    // Dresses items dropped since the last tick with their sprite.
    void dress(dangine::Scene& scene);
    int collected(const std::string& item) const;

private:
    std::map<std::string, int> items_; // collected by the player
    std::map<std::string, glm::vec3> colours_;
};

} // namespace squadfare
