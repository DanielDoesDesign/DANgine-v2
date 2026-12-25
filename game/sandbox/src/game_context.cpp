#include "game_context.h"

#include "prefabs.h"

// Every context registers the game's rules with its Scene: prefab recipes and the sleep rules.
GameContext::GameContext() {
    scene.prefabs.names = []() -> const std::vector<std::string_view>& { return prefabNames(); };
    scene.prefabs.spawn = [this](std::string_view kind, const glm::vec3& position, float yawDeg) {
        return spawnPrefab(*this, kind, position, yawDeg);
    };
    // Monsters sleep too, and stay awake while they chase, attack or have just been hurt.
    scene.sleepRules.sleeper = [](const dangine::Registry& reg, dangine::Entity e) { return reg.has<Brain>(e); };
    scene.sleepRules.fighting = [](const dangine::Registry& reg, dangine::Entity e) {
        if (const Brain* b = reg.get<Brain>(e); b && b->state != Brain::State::Wander) return true;
        const Health* h = reg.get<Health>(e);
        return h && h->hurtFlash > 0.0f;
    };
}
