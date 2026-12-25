#include "game_context.h"

#include "biomes.h"
#include "levels.h"
#include "loot.h"
#include "prefabs.h"

// Every context registers the game's rules with its Scene: prefab recipes, sleep rules and level hooks.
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
    // Streaming: level entities spawn through the game's level loading; monsters then get the danger
    // where they stand and chests opened before stay open. An unloading area takes its idle monsters,
    // bodies and pickups along (bosses, solid things and anything mid-fight stay).
    scene.levelHooks.spawnOutdoor = [this](dangine::Scene&, const nlohmann::json& entry, int index) {
        return spawnOutdoorEntity(*this, entry, index);
    };
    scene.levelHooks.spawnPlaced = [this](dangine::Scene&, std::size_t index, const nlohmann::json& entries) {
        return spawnMapEntity(*this, index, entries);
    };
    scene.levelHooks.afterSpawn = [this](dangine::Scene&) {
        levelMonsters(*this);
        restoreChests(*this);
    };
    scene.levelHooks.unloadable = [](const dangine::Registry& reg, dangine::Entity e) {
        if (!(reg.has<Brain>(e) || reg.has<dangine::Body>(e) || reg.has<Pickup>(e)) || reg.has<Boss>(e) || reg.has<dangine::Solid>(e)) return false;
        const Brain* b = reg.get<Brain>(e);
        return !b || b->state == Brain::State::Wander;
    };
}
