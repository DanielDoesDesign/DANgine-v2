#pragma once
// Chests: each holds a loot table (rows of item, count and chance, in the item vocabulary of
// town.h: "gem", "arrows", "potion", "weapon:<id>"), rolled once when the player opens it with E.
// A level entity's table is its "loot" param (edited in the editor's Properties); without one a
// chest gets defaultChestLoot(). Opened chests stay open: a flag per level and entity index.
#include "game_context.h"

#include <nlohmann/json_fwd.hpp>

#include <string>
#include <vector>

struct LootRow {
    std::string item;
    int count = 1;
    float chance = 1.0f; // 0..1, rolled per row
};

struct Chest {
    std::vector<LootRow> table;
    int index = -1; // its entry in the level file (the opened flag is "opened:<level>:<index>"); -1: not from a level file
    bool opened = false;
};

// A few gems, maybe a potion, maybe arrows.
std::vector<LootRow> defaultChestLoot();
// Rows from a "loot" param (an array of {"item", "count", "chance"}); bad rows are skipped.
std::vector<LootRow> lootFromJson(const nlohmann::json& loot);
nlohmann::json lootToJson(const std::vector<LootRow>& rows);
// The items a loot table can name (for the editor): gem, arrows, potion, then every weapon.
std::vector<std::string> lootItems();

// The prefab that shows an item (its icon): "arrows" -> quiver, "weapon:axe" -> axe, else the item.
std::string itemPrefab(std::string_view item);

// Called for a level entity after it spawns: a chest takes its table from the entry.
void setupChest(GameContext& ctx, dangine::EntityId e, const nlohmann::json& entry, int index);
// After a level loads (ctx.scene.world.name set): the chests opened before show open.
void restoreChests(GameContext& ctx);
// Opens the chest: rolls its table, gives what came up (a weapon already carried is left lying
// in front of it), shows each on the HUD's loot popup and swaps in the open model. Returns what happened.
std::string openChest(GameContext& ctx, dangine::EntityId e);
