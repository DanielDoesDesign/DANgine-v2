#include "loot.h"

#include "components.h"
#include "hud.h"
#include "prefabs.h"
#include "town.h"
#include "weapons.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <format>
#include <random>

using dangine::EntityId;
using json = nlohmann::json;

std::vector<LootRow> defaultChestLoot() {
    return {{"gem", 3, 1.0f}, {"potion", 1, 0.5f}, {"arrows", 10, 0.35f}};
}

std::vector<LootRow> lootFromJson(const json& loot) {
    std::vector<LootRow> rows;
    if (!loot.is_array()) return rows;
    for (const json& r : loot) {
        if (!r.is_object() || !r.contains("item") || !r["item"].is_string()) continue;
        rows.push_back({r["item"].get<std::string>(), std::max(1, r.value("count", 1)),
                        std::clamp(r.value("chance", 1.0f), 0.0f, 1.0f)});
    }
    return rows;
}

json lootToJson(const std::vector<LootRow>& rows) {
    json a = json::array();
    for (const LootRow& r : rows) a.push_back({{"item", r.item}, {"count", r.count}, {"chance", r.chance}});
    return a;
}

std::vector<std::string> lootItems() {
    std::vector<std::string> items = {"gem", "arrows", "potion", "shells", "spikes", "rockets"};
    for (const WeaponDef& w : weaponDefs())
        if (!w.model.empty()) items.push_back("weapon:" + w.id); // fists have no model: not an item
    return items;
}

std::string itemPrefab(std::string_view item) {
    if (item == "arrows") return "quiver";
    if (item.starts_with("weapon:")) return std::string(item.substr(7));
    return std::string(item);
}

namespace {

void showOpen(GameContext& ctx, EntityId e, Chest& c) {
    c.opened = true;
    if (dangine::ModelVisual* m = ctx.scene.registry.get<dangine::ModelVisual>(e)) m->model = &ctx.assets.chestOpen;
    ctx.scene.registry.remove<dangine::Interactable>(e);
}

} // namespace

static std::string openedFlag(const GameContext& ctx, const Chest& c) { return std::format("opened:{}:{}", ctx.scene.world.name, c.index); }

void setupChest(GameContext& ctx, EntityId e, const json& entry, int index) {
    Chest* c = ctx.scene.registry.get<Chest>(e);
    if (!c) return;
    if (entry.is_object() && entry.contains("loot")) c->table = lootFromJson(entry["loot"]);
    c->index = index;
}

void restoreChests(GameContext& ctx) {
    std::vector<EntityId> open;
    ctx.scene.registry.each<Chest>([&](EntityId e, Chest& c) {
        if (c.index >= 0 && !c.opened && ctx.scene.flags.contains(openedFlag(ctx, c))) open.push_back(e);
    });
    for (EntityId e : open) showOpen(ctx, e, *ctx.scene.registry.get<Chest>(e)); // (removes a component: not while iterating)
}

std::string openChest(GameContext& ctx, EntityId e) {
    Chest* c = ctx.scene.registry.get<Chest>(e);
    if (!c || c->opened) return "";
    static std::mt19937 rng(static_cast<unsigned>(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::uniform_real_distribution<float> roll(0.0f, 1.0f);
    int found = 0;
    for (const LootRow& r : c->table) {
        if (r.chance < 1.0f && roll(rng) >= r.chance) continue;
        ++found;
        if (!giveItem(ctx, r.item, r.count)) { // a weapon already carried: it lies in front of the chest
            if (const dangine::Transform* t = ctx.scene.registry.get<dangine::Transform>(e); t && r.item.starts_with("weapon:")) {
                const float yaw = glm::radians(t->yawDeg);
                spawnPrefab(ctx, r.item.substr(7), t->position + glm::vec3(std::sin(yaw), 0.0f, std::cos(yaw)) * 1.0f, t->yawDeg);
            }
            continue;
        }
        if (ctx.hud) ctx.hud->lootPopup(r.item, r.count, itemLabel(r.item, r.count));
    }
    if (c->index >= 0) ctx.scene.flags.insert(openedFlag(ctx, *c));
    showOpen(ctx, e, *c);
    if (!found && ctx.hud) ctx.hud->message("The chest is empty.");
    return found ? std::format("opened the chest ({} item{})", found, found == 1 ? "" : "s") : "opened an empty chest";
}
