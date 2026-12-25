#include "entity_props.h"

#include "loot.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <fstream>
#include <map>
#include <optional>
#include <set>

namespace {

using ojson = nlohmann::ordered_json;

// Per-entity params, from what the game reads. applyEntityParams (dungeons.cpp) runs for every
// entity of an outdoor level (levels.cpp loadOutdoors) and acts on those with a Portal: the
// entrance "crypt" and the ways out "exit" and "exit_door" (prefabs.cpp). Grid (dungeon) levels do
// not apply params; their ways out point back up through the level's "exit" block instead.
constexpr ParamSpec kCrypt[] = {
    {"to", ParamKind::Level, "test_room", "Level the doorway leads down to."},
    {"door", ParamKind::Spawn, "crypt_door", "Name of the arrival point outside the door (the target level's exit spawn)."},
    {"requires", ParamKind::Flag, "", "Flag that unseals the door; without it the door is always open."},
    {"sealed", ParamKind::Text, "The way is barred.", "Message shown while the door is sealed (needs \"requires\")."},
};
constexpr ParamSpec kExit[] = {
    {"to", ParamKind::Level, "overworld", "Level the stairs lead to (outdoor levels only)."},
    {"requires", ParamKind::Flag, "", "Flag that unseals the stairs (outdoor levels only)."},
    {"sealed", ParamKind::Text, "The way is barred.", "Message shown while sealed (needs \"requires\")."},
};
constexpr ParamSpec kRig[] = {
    {"model", ParamKind::Text, "assets/models/rigs/totem.bbmodel", "Blockbench model (.bbmodel) to show, animated."},
    {"clip", ParamKind::Text, "idle", "Clip (animation) it plays, looping."},
};
// No param is read for every type yet (pos / tile / yaw are the caller's).
constexpr std::array<ParamSpec, 0> kCommon{};

struct TypeSpecs {
    std::string_view type;
    std::span<const ParamSpec> params;
};
constexpr TypeSpecs kTypes[] = {{"crypt", kCrypt}, {"exit", kExit}, {"exit_door", kExit}, {"rig", kRig}};

constexpr std::string_view kCallerKeys[] = {"type", "pos", "tile", "yaw", "scale", "loot"}; // loot: the chest editor (editLootTable)

ImGuiID g_gesture = 0; // the continuous widget whose edit already reported onBeforeChange
ImGuiID g_rawId = 0;   // the raw JSON field being typed into
std::string g_rawBuf;

void beforeChange(const EditContext& ctx) {
    if (ctx.onBeforeChange) ctx.onBeforeChange();
}

// After a widget that changes every frame it is edited: one onBeforeChange per gesture.
bool continuous(const EditContext& ctx, bool changed) {
    const ImGuiID id = ImGui::GetItemID();
    if (changed && g_gesture != id) beforeChange(ctx), g_gesture = id;
    if (ImGui::IsItemDeactivated() && g_gesture == id) g_gesture = 0;
    return changed;
}

// A one-shot change (combo pick, button): its own gesture.
void oneShot(const EditContext& ctx) {
    g_gesture = 0;
    beforeChange(ctx);
}

std::optional<ojson> readJson(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary);
    if (!in) return std::nullopt;
    ojson j = ojson::parse(in, nullptr, false, true);
    if (j.is_discarded()) return std::nullopt;
    return j;
}

// Spawn names worth offering for a door leading to `level`: the spawn its exit returns to.
const std::vector<std::string>& doorSuggestions(const EditContext& ctx, const std::string& level) {
    static std::map<std::string, std::vector<std::string>> cache;
    auto [it, fresh] = cache.try_emplace(level);
    if (fresh && !ctx.mapsDir.empty() && !level.empty()) {
        if (const auto j = readJson(ctx.mapsDir / (level + ".json")); j && j->is_object()) {
            const ojson exit = j->value("exit", ojson());
            if (exit.is_object() && exit.contains("spawn") && exit["spawn"].is_string()) it->second.push_back(exit["spawn"]);
        }
    }
    return it->second;
}

// A string input with an optional dropdown of suggestions beside it.
bool stringField(const EditContext& ctx, std::string& value, const std::vector<std::string>& choices) {
    char buf[512];
    const std::size_t n = std::min(value.size(), sizeof(buf) - 1);
    std::copy_n(value.data(), n, buf);
    buf[n] = '\0';
    const float pick = choices.empty() ? 0.0f : ImGui::GetFrameHeight();
    ImGui::SetNextItemWidth(-pick - 1.0f);
    bool changed = continuous(ctx, ImGui::InputText("##v", buf, sizeof(buf)));
    if (changed) value = buf;
    if (!choices.empty()) {
        ImGui::SameLine(0.0f, 0.0f);
        if (ImGui::BeginCombo("##pick", nullptr, ImGuiComboFlags_NoPreview | ImGuiComboFlags_PopupAlignLeft)) {
            for (const std::string& c : choices) {
                if (ImGui::Selectable(c.c_str(), c == value) && c != value) {
                    oneShot(ctx);
                    value = c;
                    changed = true;
                }
            }
            ImGui::EndCombo();
        }
    }
    return changed;
}

// Any JSON value as text, committed when the field loses focus (text that is not JSON is kept as a string).
bool rawField(const EditContext& ctx, ojson& value) {
    const ImGuiID id = ImGui::GetID("##raw");
    if (g_rawId != id) {
        g_rawBuf = value.dump();
        g_rawBuf.resize(g_rawBuf.size() + 1024, '\0');
    }
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputText("##raw", g_rawBuf.data(), g_rawBuf.size());
    if (ImGui::IsItemActivated()) g_rawId = id;
    if (!ImGui::IsItemDeactivated() || g_rawId != id) return false;
    g_rawId = 0;
    const std::string text(g_rawBuf.c_str());
    ojson parsed = ojson::parse(text, nullptr, false);
    if (parsed.is_discarded()) parsed = text;
    if (parsed == value) return false;
    oneShot(ctx);
    value = std::move(parsed);
    return true;
}

bool knownField(const EditContext& ctx, const ParamSpec& spec, ojson& value, const ojson& entry) {
    if (!value.is_string()) return rawField(ctx, value); // not the shape the game reads: show it as it is
    std::string s = value.get<std::string>();
    static const std::vector<std::string> kNone;
    const std::vector<std::string>* choices = &kNone;
    if (spec.kind == ParamKind::Level) choices = &ctx.levels;
    if (spec.kind == ParamKind::Flag) choices = &ctx.flags;
    if (spec.kind == ParamKind::Spawn) {
        const ojson to = entry.value("to", ojson());
        choices = &doorSuggestions(ctx, to.is_string() ? to.get<std::string>() : "");
    }
    if (!stringField(ctx, s, *choices)) return false;
    value = s;
    return true;
}

} // namespace

std::span<const ParamSpec> entityParamSpecs(std::string_view type) {
    for (const TypeSpecs& t : kTypes) {
        if (t.type == type) return t.params;
    }
    return kCommon;
}

const ParamSpec* findEntityParam(std::string_view type, std::string_view key) {
    for (const ParamSpec& p : entityParamSpecs(type)) {
        if (p.key == key) return &p;
    }
    return nullptr;
}

std::vector<std::string> levelNames(const std::filesystem::path& mapsDir) {
    std::vector<std::string> out;
    std::error_code ec;
    for (const auto& f : std::filesystem::directory_iterator(mapsDir, ec)) {
        if (f.path().extension() == ".json") out.push_back(f.path().stem().string());
    }
    std::sort(out.begin(), out.end());
    return out;
}

std::vector<std::string> listFlags(const std::filesystem::path& mapsDir) {
    std::set<std::string> flags;
    const auto add = [&](const ojson& v) {
        if (v.is_string() && !v.get<std::string>().empty()) flags.insert(v.get<std::string>());
    };
    for (const std::string& level : levelNames(mapsDir)) {
        const auto j = readJson(mapsDir / (level + ".json"));
        if (!j || !j->is_object()) continue;
        add(j->value("clears", ojson()));
        for (const ojson& e : j->value("entities", ojson::array())) {
            if (e.is_object()) add(e.value("requires", ojson()));
        }
    }
    return {flags.begin(), flags.end()};
}

bool editEntityProperties(ojson& entry, const EditContext& ctx) {
    if (!entry.is_object()) return false;
    const std::string type = entry.value("type", std::string());
    bool changed = false;
    std::string remove;
    for (auto& [key, value] : entry.items()) {
        if (std::find(std::begin(kCallerKeys), std::end(kCallerKeys), key) != std::end(kCallerKeys)) continue;
        const ParamSpec* spec = findEntityParam(type, key);
        ImGui::PushID(key.c_str());
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(key.c_str());
        if (spec && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", spec->help);
        if (!spec) {
            ImGui::SameLine();
            ImGui::TextDisabled("(not read by the game)");
        }
        ImGui::SameLine();
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - ImGui::GetFrameHeight());
        if (ImGui::Button("x", {ImGui::GetFrameHeight(), 0.0f})) remove = key;
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Remove %s", key.c_str());
        changed |= spec ? knownField(ctx, *spec, value, entry) : rawField(ctx, value);
        ImGui::PopID();
    }
    if (!remove.empty()) {
        oneShot(ctx);
        entry.erase(remove);
        changed = true;
    }

    std::vector<const ParamSpec*> missing;
    for (const ParamSpec& p : entityParamSpecs(type)) {
        if (!entry.contains(p.key)) missing.push_back(&p);
    }
    if (!missing.empty()) {
        ImGui::SetNextItemWidth(-1.0f);
        if (ImGui::BeginCombo("##add", "Add parameter...")) {
            for (const ParamSpec* p : missing) {
                if (ImGui::Selectable(p->key)) {
                    oneShot(ctx);
                    entry[p->key] = p->fallback;
                    changed = true;
                }
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", p->help);
            }
            ImGui::EndCombo();
        }
    }
    return changed;
}

bool editLootTable(ojson& entry, const EditContext& ctx) {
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
                    if (ImGui::Selectable(it.c_str(), it == item) && it != item) oneShot(ctx), row["item"] = it, changed = true;
                }
                ImGui::EndCombo();
            }
            ImGui::TableNextColumn();
            ImGui::SetNextItemWidth(-FLT_MIN);
            int count = row.value("count", 1);
            if (continuous(ctx, ImGui::DragInt("##count", &count, 0.2f, 1, 999))) row["count"] = std::max(1, count), changed = true;
            ImGui::TableNextColumn();
            ImGui::SetNextItemWidth(-FLT_MIN);
            float pct = row.value("chance", 1.0f) * 100.0f;
            if (continuous(ctx, ImGui::SliderFloat("##chance", &pct, 0.0f, 100.0f, "%.0f%%"))) {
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
    if (removeRow >= 0) oneShot(ctx), rows.erase(static_cast<std::size_t>(removeRow)), changed = true;
    if (ImGui::Button("Add item")) oneShot(ctx), rows.push_back({{"item", "gem"}, {"count", 1}, {"chance", 1.0}}), changed = true;
    if (own) {
        ImGui::SameLine();
        if (ImGui::Button("Use the default")) oneShot(ctx), entry.erase("loot");
        if (!entry.contains("loot")) return true;
    }
    if (changed) entry["loot"] = rows;
    return changed;
}
