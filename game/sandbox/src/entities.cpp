#include "entities.h"

#include "hud.h"
#include "player.h"

#include <algorithm>
#include <cmath>
#include <format>

namespace {
constexpr float kBarrelHalf = 0.4f;
constexpr float kBarrelHeight = 1.1f;
constexpr float kPickupRadius = 0.7f;
} // namespace

bool Entities::load(const dangine::GridMap& map, dangine::Renderer& r, dangine::CollisionWorld& world) {
    torchTex_ = dangine::loadTexture(r, "assets/textures/torch.png");
    barrelTex_ = dangine::loadTexture(r, "assets/textures/barrel.png");
    gemTex_ = dangine::loadTexture(r, "assets/textures/gem.png");
    entities_.clear();
    float phase = 0.0f;
    for (const dangine::MapEntity& e : map.entities) {
        if (e.type != "torch" && e.type != "barrel" && e.type != "gem") {
            dangine::log::warn("sandbox: unknown entity type '{}' ignored", e.type);
            continue;
        }
        entities_.push_back({e.type, e.position, true, phase});
        phase += 0.37f;
        if (e.type == "barrel") {
            world.addBox({e.position + glm::vec3(-kBarrelHalf, 0.0f, -kBarrelHalf),
                          e.position + glm::vec3(kBarrelHalf, kBarrelHeight, kBarrelHalf)});
        }
    }
    dangine::log::info("sandbox: {} entities", entities_.size());
    return torchTex_ && barrelTex_ && gemTex_;
}

void Entities::reset() {
    for (Entity& e : entities_) e.active = true;
    gemsTaken_ = 0;
}

int Entities::gemsTotal() const {
    return static_cast<int>(std::count_if(entities_.begin(), entities_.end(), [](const Entity& e) { return e.type == "gem"; }));
}

void Entities::update(const Player& player, Hud& hud) {
    const glm::vec3 feet = player.body().position;
    for (Entity& e : entities_) {
        if (!e.active || e.type != "gem") continue;
        if (std::hypot(feet.x - e.position.x, feet.z - e.position.z) < kPickupRadius && feet.y < 1.0f) {
            e.active = false;
            ++gemsTaken_;
            hud.message(gemsTaken_ == gemsTotal() ? std::format("You take the last gem! ({0}/{0})", gemsTotal())
                                                  : std::format("You pick up a gem. ({}/{})", gemsTaken_, gemsTotal()));
        }
    }
}

void Entities::draw(dangine::Renderer& r, double time) const {
    for (const Entity& e : entities_) {
        if (!e.active) continue;
        const double t = time + e.phase;
        if (e.type == "torch") {
            const int frame = static_cast<int>(t * 8.0) % 4;
            r.drawSprite(torchTex_, e.position, {0.8f, 1.6f}, dangine::spriteFrame(frame, 4));
        } else if (e.type == "barrel") {
            r.drawSprite(barrelTex_, e.position, {1.0f, 1.0f});
        } else if (e.type == "gem") {
            const float bob = 0.35f + 0.08f * static_cast<float>(std::sin(t * 3.0));
            const int frame = static_cast<int>(t * 6.0) % 4;
            r.drawSprite(gemTex_, e.position + glm::vec3(0.0f, bob, 0.0f), {0.45f, 0.45f}, dangine::spriteFrame(frame, 4));
        }
    }
}
