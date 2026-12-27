// The studio's Tweaks panel (Tables tab): the tweaks not baked yet (tweaks.h), with revert, clear and
// bake. Bake sends each to its real home: a table cell into its CSV (the table's Save), a placed
// entity's into its level file (the entry's "components"); a kind's is a C++ default, listed for the
// LLM (console tweaks_bake_list).
#include <dangine/editor/editor.h>

#include <dangine/console.h>
#include <dangine/editor/data_tables_window.h>
#include <dangine/files.h>
#include <dangine/levels.h>
#include <dangine/scene.h>
#include <dangine/tweaks.h>

#include <imgui.h>

#include <format>
#include <fstream>
#include <set>

namespace dangine {

namespace {

// The level's file as the editor would load it: the source tree's when the game has one.
bool readLevelFile(const std::string& level, nlohmann::ordered_json& doc) {
    for (const std::filesystem::path& dir : {sourceAssets().empty() ? std::filesystem::path() : sourceAssets() / "maps",
                                             std::filesystem::path("assets/maps")}) {
        if (dir.empty()) continue;
        std::ifstream in(dir / levelFileName(level));
        if (!in) continue;
        doc = nlohmann::ordered_json::parse(in, nullptr, false);
        return !doc.is_discarded();
    }
    return false;
}

const char* scopeName(Tweak::Scope s) {
    return s == Tweak::Scope::Kind ? "kind" : s == Tweak::Scope::Entity ? "entity" : "cell";
}

} // namespace

// A placed entity's tweak into its level file: the entry's "components" (the layer under the
// tweaks), so it holds after the tweak goes. The open level's document takes it when it is that one.
bool Editor::bakeEntityTweak(const Tweak& tweak, std::string& message) {
    const Tweak t = tweak; // `tweak` may live in the list dropTweak changes
    const bool open = doc_.value("_level", std::string()) == t.level || (!savedAs_.empty() && savedAs_ == t.level && scene_->world.name == t.level);
    nlohmann::ordered_json doc;
    if (open) flush(), doc = doc_;
    else if (!readLevelFile(t.level, doc)) return message = "cannot read level " + t.level, false;
    nlohmann::ordered_json& entries = doc["entities"];
    if (!entries.is_array() || t.index < 0 || t.index >= static_cast<int>(entries.size()))
        return message = std::format("level {} has no entry #{}", t.level, t.index), false;
    entries[static_cast<std::size_t>(t.index)]["components"][t.component][t.field] = t.value;
    if (open) {
        doc_ = doc;
        dirty_ = true;
        if (!save(t.level, message)) return false;
    } else {
        doc.erase("_level");
        if (!writeLevel(t.level, doc)) return message = "cannot write level " + t.level, false;
    }
    dropTweak(t.key());
    message = std::format("baked {} into {}", t.key(), levelFileName(t.level));
    return true;
}

bool Editor::bakeTweak(const Tweak& tweak, std::string& message) {
    const Tweak t = tweak; // `tweak` may live in the list baking changes
    switch (t.scope) {
    case Tweak::Scope::Cell: return dataTablesSave(t.table, message); // the table's Save bakes all its cells
    case Tweak::Scope::Entity: return bakeEntityTweak(t, message);
    case Tweak::Scope::Kind: break;
    }
    message = t.key() + " is a C++ default: ask for it to be baked (tweaks_bake_list)";
    return false;
}

// Every table and entity tweak baked; the number baked (kind tweaks stay, for the C++).
int Editor::bakeAllTweaks(std::string& message) {
    int n = 0;
    std::set<std::string> tables;
    std::vector<Tweak> entities;
    for (const Tweak& t : tweaks()) {
        if (t.scope == Tweak::Scope::Cell) tables.insert(t.table);
        if (t.scope == Tweak::Scope::Entity) entities.push_back(t);
    }
    std::string m;
    for (const std::string& table : tables) n += dataTablesSave(table, m) ? 1 : 0;
    for (const Tweak& t : entities) n += bakeEntityTweak(t, m) ? 1 : 0;
    int kinds = 0;
    for (const Tweak& t : tweaks()) kinds += t.scope == Tweak::Scope::Kind;
    message = std::format("baked {} table(s) and entity tweak(s)", n) + (kinds ? std::format("; {} kind tweak(s) left for the C++ (tweaks_bake_list)", kinds) : "");
    return n;
}

void Editor::tweaksPanel() {
    if (!kTweaksEnabled) return ImGui::TextDisabled("Tweaks are off in release builds.");
    const std::vector<Tweak>& list = tweaks();
    ImGui::Text("%d tweak(s)", static_cast<int>(list.size()));
    ImGui::SameLine();
    ImGui::TextDisabled("(?)");
    ImGui::SetItemTooltip("Edits not baked yet, kept in %s.\nBake: a table cell into its CSV, an entity's into its level file;\n"
                          "a kind's is a C++ default (console tweaks_bake_list).",
                          tweaksPath().string().c_str());
    ImGui::BeginDisabled(list.empty());
    if (ImGui::Button("Bake all")) bakeAllTweaks(tweakStatus_);
    ImGui::SameLine();
    if (ImGui::Button("Clear all")) ImGui::OpenPopup("##clear_tweaks");
    ImGui::EndDisabled();
    if (ImGui::BeginPopup("##clear_tweaks")) {
        ImGui::TextUnformatted("Forget every tweak? The old values come back.");
        if (ImGui::Button("Clear all tweaks")) {
            const std::size_t n = list.size();
            clearTweaks(*scene_);
            tweakStatus_ = std::format("cleared {} tweak(s)", n);
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    if (!tweakStatus_.empty()) ImGui::TextWrapped("%s", tweakStatus_.c_str());
    ImGui::Separator();
    if (list.empty()) return ImGui::TextDisabled("No tweaks: every value is as its file says.");
    if (!ImGui::BeginTable("##tweaks", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp)) return;
    ImGui::TableSetupColumn("Where");
    ImGui::TableSetupColumn("What");
    ImGui::TableSetupColumn("Value");
    ImGui::TableSetupColumn("##do", ImGuiTableColumnFlags_WidthFixed);
    ImGui::TableHeadersRow();
    std::optional<std::string> revert;
    std::optional<Tweak> bake;
    for (std::size_t i = 0; i < list.size(); ++i) {
        const Tweak& t = list[i];
        ImGui::PushID(static_cast<int>(i));
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(t.where().c_str());
        ImGui::SetItemTooltip("%s tweak", scopeName(t.scope));
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(t.scope == Tweak::Scope::Cell ? t.column.c_str() : (t.component + "." + t.field).c_str());
        ImGui::TableNextColumn();
        const std::string value = t.value.is_string() ? t.value.get<std::string>() : t.value.dump();
        const std::string was = t.was.is_null() ? "?" : t.was.is_string() ? t.was.get<std::string>() : t.was.dump();
        ImGui::TextUnformatted(value.c_str());
        ImGui::SetItemTooltip("was %s", was.c_str());
        ImGui::TableNextColumn();
        if (ImGui::SmallButton("Revert")) revert = t.key();
        ImGui::SameLine();
        ImGui::BeginDisabled(t.scope == Tweak::Scope::Kind);
        if (ImGui::SmallButton("Bake")) bake = t;
        ImGui::EndDisabled();
        if (t.scope == Tweak::Scope::Kind) ImGui::SetItemTooltip("A C++ default: ask for it (tweaks_bake_list)");
        else if (t.scope == Tweak::Scope::Cell) ImGui::SetItemTooltip("Saves %s.csv: every tweaked cell of it", t.table.c_str());
        else ImGui::SetItemTooltip("Into %s", levelFileName(t.level).c_str());
        ImGui::PopID();
    }
    ImGui::EndTable();
    // After the loop: each changes the list.
    if (revert) revertTweak(*scene_, *revert), tweakStatus_ = "reverted " + *revert;
    if (bake) bakeTweak(*bake, tweakStatus_);
}

void Editor::registerTweakBakeCommands() {
    console().addCommand("tweaks_bake", "tweaks_bake <index|all>: bake a tweak (see tweaks) into its home: a table cell's table into its CSV, "
                                        "an entity's into its level file (kind tweaks: tweaks_bake_list)",
                         [this](const Console::Args& a, std::string& out) {
                             if (!hasScene()) return void(out += "no scene\n");
                             std::string message;
                             if (a.size() > 1 && a[1] == "all") {
                                 bakeAllTweaks(message);
                             } else {
                                 const std::size_t i = a.size() > 1 ? std::stoul(a[1]) : tweaks().size();
                                 if (i >= tweaks().size()) return void(out += "no such tweak (see tweaks)\n");
                                 bakeTweak(tweaks()[i], message);
                             }
                             out += message + "\n";
                         });
}

} // namespace dangine
