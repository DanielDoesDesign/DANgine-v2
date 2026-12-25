#include "entity_params.h"

#include "loot.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>

namespace {

using ojson = nlohmann::ordered_json;

// Per-entity params, from what the game reads. applyEntityParams (dungeons.cpp) runs for every
// entity of an outdoor level (levels.cpp loadOutdoors) and acts on those with a Portal: the
// entrance "crypt" and the ways out "exit" and "exit_door" (prefabs.cpp). Grid (dungeon) levels do
// not apply params; their ways out point back up through the level's "exit" block instead.
constexpr dangine::ParamSpec kCrypt[] = {
    {"to", dangine::ParamKind::Level, "test_room", "Level the doorway leads down to."},
    {"door", dangine::ParamKind::Spawn, "crypt_door", "Name of the arrival point outside the door (the target level's exit spawn)."},
    {"requires", dangine::ParamKind::Flag, "", "Flag that unseals the door; without it the door is always open."},
    {"sealed", dangine::ParamKind::Text, "The way is barred.", "Message shown while the door is sealed (needs \"requires\")."},
};
constexpr dangine::ParamSpec kExit[] = {
    {"to", dangine::ParamKind::Level, "overworld", "Level the stairs lead to (outdoor levels only)."},
    {"requires", dangine::ParamKind::Flag, "", "Flag that unseals the stairs (outdoor levels only)."},
    {"sealed", dangine::ParamKind::Text, "The way is barred.", "Message shown while sealed (needs \"requires\")."},
};
constexpr dangine::ParamSpec kRig[] = {
    {"model", dangine::ParamKind::Text, "assets/models/rigs/totem.bbmodel", "Blockbench model (.bbmodel) to show, animated."},
    {"clip", dangine::ParamKind::Text, "idle", "Clip (animation) it plays, looping."},
};
// No param is read for every type yet (pos / tile / yaw are the caller's).
constexpr std::array<dangine::ParamSpec, 0> kCommon{};

struct TypeSpecs {
    std::string_view type;
    std::span<const dangine::ParamSpec> params;
};
constexpr TypeSpecs kTypes[] = {{"crypt", kCrypt}, {"exit", kExit}, {"exit_door", kExit}, {"rig", kRig}};

} // namespace

std::span<const dangine::ParamSpec> entityParamSpecs(std::string_view type) {
    for (const TypeSpecs& t : kTypes) {
        if (t.type == type) return t.params;
    }
    return kCommon;
}

const dangine::ParamSpec* findEntityParam(std::string_view type, std::string_view key) {
    for (const dangine::ParamSpec& p : entityParamSpecs(type)) {
        if (p.key == key) return &p;
    }
    return nullptr;
}

bool editLootTable(ojson& entry, const dangine::EditContext& ctx) {
    ImGui::SeparatorText("Loot table");
    const bool own = entry.contains("loot") && entry["loot"].is_array();
    ojson rows = own ? entry["loot"] : ojson::parse(lootToJson(defaultChestLoot()).dump());
    if (!own) ImGui::TextDisabled("The default table (any change makes it this chest's own)");
    static const std::vector<std::string> items = lootItems();
    bool changed = false;
    int removeRow = -1;
    if (ImGui::BeginTable("##loot", 4, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_RowBg)) {
        ImGui::TableSetupColumn("Item", ImGuiTableColumnFlags_WidthStretch, 3.0f);
        ImGui::TableSetupColumn("Count", ImGuiTableColumnFlags_WidthStretch, 1.4f);
        ImGui::TableSetupColumn("Chance", ImGuiTableColumnFlags_WidthStretch, 2.0f);
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFrameHeight());
        ImGui::TableHeadersRow();
        for (std::size_t i = 0; i < rows.size(); ++i) {
            ojson& row = rows[i];
            ImGui::PushID(static_cast<int>(i));
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::SetNextItemWidth(-FLT_MIN);
            const std::string item = row.value("item", std::string("gem"));
            if (ImGui::BeginCombo("##item", item.c_str())) {
                for (const std::string& it : items) {
                    if (ImGui::Selectable(it.c_str(), it == item) && it != item) dangine::propsOneShot(ctx), row["item"] = it, changed = true;
                }
                ImGui::EndCombo();
            }
            ImGui::TableNextColumn();
            ImGui::SetNextItemWidth(-FLT_MIN);
            int count = row.value("count", 1);
            if (dangine::propsContinuous(ctx, ImGui::DragInt("##count", &count, 0.2f, 1, 999))) row["count"] = std::max(1, count), changed = true;
            ImGui::TableNextColumn();
            ImGui::SetNextItemWidth(-FLT_MIN);
            float pct = row.value("chance", 1.0f) * 100.0f;
            if (dangine::propsContinuous(ctx, ImGui::SliderFloat("##chance", &pct, 0.0f, 100.0f, "%.0f%%"))) {
                row["chance"] = std::round(std::clamp(pct, 0.0f, 100.0f)) / 100.0f;
                changed = true;
            }
            ImGui::TableNextColumn();
            if (ImGui::SmallButton("x")) removeRow = static_cast<int>(i);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Remove this row");
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (removeRow >= 0) dangine::propsOneShot(ctx), rows.erase(static_cast<std::size_t>(removeRow)), changed = true;
    if (ImGui::Button("Add item")) dangine::propsOneShot(ctx), rows.push_back({{"item", "gem"}, {"count", 1}, {"chance", 1.0}}), changed = true;
    if (own) {
        ImGui::SameLine();
        if (ImGui::Button("Use the default")) dangine::propsOneShot(ctx), entry.erase("loot");
        if (!entry.contains("loot")) return true;
    }
    if (changed) entry["loot"] = rows;
    return changed;
}
