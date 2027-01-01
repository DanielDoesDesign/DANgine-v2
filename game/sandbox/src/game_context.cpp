#include "game_context.h"

#include "biomes.h"
#include "dungeons.h"
#include "entity_params.h"
#include "gallery.h"
#include "game_errands.h"
#include <dangine/conversation.h>
#include "hud.h"
#include "progression.h"
#include <dangine/quests.h>
#include "town.h"
#include <dangine/levels.h>
#include "loot.h"
#include <dangine/player.h>
#include "prefabs.h"

#include <nlohmann/json.hpp>

#include <format>
#include <memory>

// Every context registers the game's rules with its Scene: prefab recipes, sleep rules and level hooks.
GameContext::GameContext() {
    scene.prefabs.names = []() -> const std::vector<std::string_view>& { return prefabNames(); };
    scene.prefabs.spawn = [this](std::string_view kind, const glm::vec3& position, float yawDeg) {
        return spawnPrefab(*this, kind, position, yawDeg);
    };
    scene.prefabs.params = entityParamSpecs;
    scene.prefabs.groups = {"Items", "Enemies", "NPCs", "Level"}; // the editor's outliner folders, in order
    scene.prefabs.group = [](std::string_view kind) -> std::string_view {
        switch (prefabGroup(kind)) {
        case PrefabGroup::Items: return "Items";
        case PrefabGroup::Enemies: return "Enemies";
        case PrefabGroup::Npcs: return "NPCs";
        default: return "Level";
        }
    };
    // The editor's thumbnails spawn prefabs into a context of their own, sharing this one's assets.
    scene.prefabs.scratch = [this] {
        auto scratch = std::make_shared<GameContext>();
        scratch->assets = assets;             // handles only: the fixed models
        scratch->scene.assets = scene.assets; // and the shared caches (copies of handles, rigs shared)
        return std::shared_ptr<dangine::Scene>(scratch, &scratch->scene);
    };
    // Monsters sleep too, and stay awake while they chase, attack or have just been hurt.
    scene.sleepRules.sleeper = [](const dangine::Registry& reg, dangine::EntityId e) { return reg.has<Brain>(e); };
    scene.sleepRules.fighting = [](const dangine::Registry& reg, dangine::EntityId e) {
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
    scene.levelHooks.unloadable = [](const dangine::Registry& reg, dangine::EntityId e) {
        if (!(reg.has<Brain>(e) || reg.has<dangine::Body>(e) || reg.has<Pickup>(e)) || reg.has<Boss>(e) || reg.has<dangine::Solid>(e)) return false;
        const Brain* b = reg.get<Brain>(e);
        return !b || b->state == Brain::State::Wander;
    };
    // The engine's systems: a line for the player goes to the HUD; anything just hurt flashes red.
    scene.say = [this](const std::string& text) {
        if (hud) hud->message(text);
    };
    scene.lookText = [this](dangine::Scene&) { return ::lookText(*this); }; // the gallery's exhibit labels
    // Entering a level: its title card. Respawning: the player carries nothing over.
    scene.levelHooks.entered = [this](dangine::Scene& s) {
        if (!hud) return;
        hud->setTitle(s.world.title);
        hud->fadeIn(0.8);
        hud->message(std::format("{}.", s.world.title));
    };
    scene.levelHooks.respawn = [](dangine::Scene& s) {
        s.registry.remove<Health>(s.playerEntity);
        s.registry.remove<Inventory>(s.playerEntity);
        s.registry.remove<Armory>(s.playerEntity);
        s.registry.remove<Experience>(s.playerEntity);
    };
    scene.flashRed = [](const dangine::Registry& reg, dangine::EntityId e) {
        const Health* h = reg.get<Health>(e);
        return h && h->hurtFlash > 0.0f;
    };
    // Quests and conversations: the banner and the payout (gems, items, experience), items by name,
    // and the "shop" effect (opens the speaker's Shop).
    scene.story.banner = [this](const std::string& title, const std::string& sub) {
        if (hud) hud->banner(title, sub);
    };
    scene.story.reward = [this](dangine::Scene&, const dangine::Quest& q) {
        const int gems = q.reward.value("gems", 0);
        if (Inventory* inv = scene.registry.get<Inventory>(scene.playerEntity); inv && gems > 0) {
            inv->gems += gems;
            if (hud) hud->message(std::format("You receive {} gems.", gems));
        }
        for (const auto& [item, count] : q.items) {
            if (giveItem(*this, item, count) && hud) hud->message(std::format("You receive {}.", itemLabel(item, count)));
        }
        giveXp(*this, q.reward.value("xp", 0), q.title);
    };
    scene.story.give = [this](dangine::Scene&, const std::string& item, int count) {
        return giveItem(*this, item, count) ? itemLabel(item, count) : std::string();
    };
    dangine::addConversationEffect("shop", 1);
    scene.story.effect = [this](dangine::Scene&, dangine::EntityId self, const std::vector<std::string>& w) {
        if (w[0] == "shop" && scene.registry.has<Shop>(self)) openShop = self;
    };
    registerLevelRules();
    registerHuntErrand(*this);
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
        scene.errand.target = dangine::kNoEntity; // entities are gone; an enter errand notices the level change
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
    hooks.entityParams = [this](dangine::Scene&, dangine::EntityId e, const nlohmann::json& entry, int index) {
        if (scene.world.terrain) applyEntityParams(*this, e, entry); // outdoor entries: portals' "to", "door", "requires"
        setupChest(*this, e, entry, index);
    };
    hooks.finish = [this](dangine::Scene&, const nlohmann::json& j) {
        if (j.contains("generate")) scene.world.title += " [generated]"; // a seeded layout, not a hand-made map
        finishDungeon(*this, j);
        if (j.contains("gallery")) finishGallery(*this, j);
    };
    hooks.levelLoaded = [carried](dangine::Scene& scene) {
        dangine::makePlayerEntity(scene); // the visitor arrives with the level
        auto& reg = scene.registry;
        reg.add<Health>(scene.playerEntity, carried->health);
        reg.add<Inventory>(scene.playerEntity, carried->inventory);
        reg.add<Armory>(scene.playerEntity, carried->armory);
        reg.add<Experience>(scene.playerEntity, carried->experience);
        reg.add<PlayerTag>(scene.playerEntity);
    };
    hooks.roamer = [](const dangine::Registry& reg, dangine::EntityId e) { return reg.has<Brain>(e); }; // monsters
}
