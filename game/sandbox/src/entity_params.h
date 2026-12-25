#pragma once
// The sandbox's entity params: what each prefab type reads from its level-file entry (a table,
// derived from applyEntityParams in dungeons.cpp), given to the editor through
// scene.prefabs.params, and the chest's loot-table panel.
#include <dangine/editor/entity_props.h>

#include <nlohmann/json.hpp>

#include <span>
#include <string_view>

// The params entities of `type` understand; types without any get the common set.
std::span<const dangine::ParamSpec> entityParamSpecs(std::string_view type);
const dangine::ParamSpec* findEntityParam(std::string_view type, std::string_view key);

// A chest's loot table ("loot": rows of item, count, chance; loot.h): one row per item with a
// remove button, "Add item", and "Use the default" to drop the chest's own table. True when it changed.
bool editLootTable(nlohmann::ordered_json& entry, const dangine::EditContext& ctx);
