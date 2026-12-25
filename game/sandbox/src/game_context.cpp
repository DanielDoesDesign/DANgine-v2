#include "game_context.h"

#include "biomes.h"
#include "dungeons.h"
#include "gallery.h"
#include <dangine/levels.h>
#include "loot.h"
#include "player.h"
#include "prefabs.h"

#include <nlohmann/json.hpp>

#include <memory>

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
    // After entities spawn, monsters get the danger where they stand and chests opened before stay
    // open. An unloading area takes its idle monsters, bodies and pickups along (bosses, solid things
    // and anything mid-fight stay).
    scene.levelHooks.afterSpawn = [this](dangine::Scene&) {
        levelMonsters(*this);
        restoreChests(*this);
    };
    scene.levelHooks.unloadable = [](const dangine::Registry& reg, dangine::Entity e) {
        if (!(reg.has<Brain>(e) || reg.has<dangine::Body>(e) || reg.has<Pickup>(e)) || reg.has<Boss>(e) || reg.has<dangine::Solid>(e)) return false;
        const Brain* b = reg.get<Brain>(e);
        return !b || b->state == Brain::State::Wander;
    };
    registerLevelRules();
}

// Loading a level: the player's Health, Inventory, Armory and Experience carry across; a level's
// "danger", "generate" (the dungeon generator) and "gallery" are the game's; so are portal params,
// chest loot, exit doors and bosses (dungeons.h), and the gallery's exhibits.
void GameContext::registerLevelRules() {
    struct Carried {
        Health health;
        Inventory inventory;
        Armory armory;
        Experience experience;
    };
    const auto carried = std::make_shared<Carried>();
    dangine::LevelHooks& hooks = scene.levelHooks;
    hooks.clearing = [this, carried](dangine::Scene&) {
        *carried = {};
        const auto& reg = scene.registry;
        if (const Experience* x = reg.get<Experience>(scene.playerEntity)) carried->experience = *x;
        if (const Armory* a = reg.get<Armory>(scene.playerEntity)) carried->armory = *a;
        carried->armory.cooldown = 0.0f;
        if (const Health* h = reg.get<Health>(scene.playerEntity)) carried->health = *h;
        if (const Inventory* i = reg.get<Inventory>(scene.playerEntity)) carried->inventory = *i;
        openShop = dangine::kNoEntity;
        errand.target = dangine::kNoEntity; // entities are gone; an enter errand notices the level change
        biomeDanger.clear();
        region = -1;
        danger = 1;
    };
    hooks.build = [this](dangine::Scene&, nlohmann::json& j) {
        danger = j.value("danger", 1);
        const bool built = j.contains("generate") || j.contains("gallery");
        if (j.contains("generate")) j = buildGeneratedDungeon(j);
        if (j.contains("gallery")) j = buildGallery(j, *this);
        if (j.contains("terrain")) biomeDanger = parseBiomeDanger(j.value("biomes", nlohmann::json::array()));
        return built;
    };
    hooks.entityParams = [this](dangine::Scene&, dangine::Entity e, const nlohmann::json& entry, int index) {
        if (scene.world.terrain) applyEntityParams(*this, e, entry); // outdoor entries: portals' "to", "door", "requires"
        setupChest(*this, e, entry, index);
    };
    hooks.finish = [this](dangine::Scene&, const nlohmann::json& j) {
        if (j.contains("generate")) scene.world.title += " [generated]"; // a seeded layout, not a hand-made map
        finishDungeon(*this, j);
        if (j.contains("gallery")) finishGallery(*this, j);
    };
    hooks.placePlayer = [this, carried](dangine::Scene&, const dangine::SpawnPoint& sp) {
        Player& p = *player;
        p.spawn(scene.world.map, scene.world.collision);
        p.teleport(sp.position + glm::vec3(0.0f, 0.05f, 0.0f));
        p.lookAngles(sp.yawDeg, 0.0f);
        p.setViewDistance(scene.world.view.viewDistance);
        auto& reg = scene.registry;
        scene.playerEntity = reg.create();
        reg.add<dangine::Name>(scene.playerEntity, {"player"});
        reg.add<dangine::Transform>(scene.playerEntity, {p.body().position});
        reg.add<Health>(scene.playerEntity, carried->health);
        reg.add<Inventory>(scene.playerEntity, carried->inventory);
        reg.add<Armory>(scene.playerEntity, carried->armory);
        reg.add<Experience>(scene.playerEntity, carried->experience);
        reg.add<PlayerTag>(scene.playerEntity);
    };
    hooks.roamer = [](const dangine::Registry& reg, dangine::Entity e) { return reg.has<Brain>(e); }; // monsters
    hooks.eye = [this] { return player->camera().position; };
}
