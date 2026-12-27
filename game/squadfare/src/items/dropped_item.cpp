#include "items/dropped_item.h"

#include "common/dot_sprite.h"
#include "items/inventory.h"

#include <dangine/components.h>
#include <dangine/devtools.h>
#include <dangine/loot/pickup.h>
#include <dangine/particles/particles.h>
#include <dangine/scene.h>

#include <utility>
#include <vector>

namespace squadfare {

using namespace dangine;
namespace lt = dangine::loot;

void DroppedItems::init(particles::ParticleSystem& particles) {
    colours_ = {{"coin", {1.0f, 0.82f, 0.2f}}, {"bullets", {0.8f, 0.8f, 0.85f}}};
    particles.define({.name = "pickup", .count = 8, .speedMin = 0.4f, .speedMax = 1.0f, .lifeMin = 0.25f, .lifeMax = 0.45f,
                      .sizeStart = 0.05f, .sizeEnd = 0.02f, .colorStart = {1.0f, 0.95f, 0.5f, 1.0f}, .colorEnd = {1.0f, 0.7f, 0.1f, 1.0f},
                      .gravity = -1.0f, .drag = 2.0f});
    lt::onCollected([this, &particles](Scene& s, EntityId collector, const std::string& item, int count) {
        if (collector != s.playerEntity) return;
        items_[item] += count;
        if (Inventory* inv = s.registry.get<Inventory>(collector)) inv->add(item, count); // the agent's inventory: coins, ammo
        if (const Transform* t = s.registry.get<Transform>(collector)) particles.burst("pickup", t->position + glm::vec3(0.0f, 0.3f, 0.0f));
    });
    watch("sf_coins", [this] { return static_cast<double>(collected("coin")); }, "coins the player has picked up");
}

int DroppedItems::collected(const std::string& item) const {
    const auto it = items_.find(item);
    return it == items_.end() ? 0 : it->second;
}

void DroppedItems::dress(Scene& scene) {
    if (!scene.renderer) return;
    Registry& reg = scene.registry;
    std::vector<std::pair<EntityId, glm::vec3>> fresh; // added after the loop (a new store would move under it)
    reg.each<lt::Pickup>([&](EntityId e, lt::Pickup& p) {
        if (reg.has<SpriteVisual>(e)) return;
        const auto it = colours_.find(p.item);
        fresh.emplace_back(e, it == colours_.end() ? glm::vec3(1.0f) : it->second);
    });
    for (const auto& [e, rgb] : fresh) {
        reg.add<SpriteVisual>(e, {.texture = dotSprite(*scene.renderer, rgb), .size = glm::vec2(0.14f), .lift = -0.07f, .minLight = 0.6f,
                                  .facing = SpriteFacing::Camera, .depthOffset = 0.1f});
        reg.add<BlobShadow>(e, {.radius = 0.05f});
    }
}

} // namespace squadfare
