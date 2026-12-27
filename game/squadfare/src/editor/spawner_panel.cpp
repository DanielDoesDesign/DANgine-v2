#include "editor/spawner_panel.h"

#include "agents/archetypes.h"
#include "buildings/spawner/spawner.h"
#include "buildings/spawner/spawner_difficulty.h"
#include "navigation/tile_navigation.h"

#include <dangine/combat/damage.h>
#include <dangine/components.h>
#include <dangine/cvar.h>
#include <dangine/data_table.h>
#include <dangine/editor/editor.h>
#include <dangine/editor/entity_props.h>
#include <dangine/files.h>
#include <dangine/speech_bubble.h>

#include <imgui.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <filesystem>
#include <format>
#include <string>

namespace squadfare {

using namespace dangine;
namespace cb = dangine::combat;

namespace {
constexpr std::array<float, 7> kTimePresets{0.5f, 1.0f, 1.5f, 2.0f, 3.0f, 5.0f, 10.0f}; // TIME_PRESETS_MINUTES

bool isSpawner(const nlohmann::ordered_json& entry) { return entry.value("type", std::string()) == "spawner"; }

// The level entry's settings (the Selection panel, under its params): true when the entry changed.
bool spawnerProperties(nlohmann::ordered_json& entry, const EditContext& ctx) {
    if (!isSpawner(entry)) return false;
    if (!entry["props"].is_object()) entry["props"] = nlohmann::ordered_json::object();
    nlohmann::ordered_json& props = entry["props"];
    bool changed = false;
    const auto change = [&] { // one undo step per edit
        if (!changed && ctx.onBeforeChange) ctx.onBeforeChange();
        changed = true;
    };
    ImGui::PushStyleColor(ImGuiCol_Text, editorGameColour());
    ImGui::SeparatorText("Spawner");
    ImGui::PopStyleColor();

    // Mode: Manual, or a difficulty level (_populate_mode_box).
    const int levels = static_cast<int>(spawnerDifficulties().size());
    const bool manual = props.value("spawn_mode", 1) == 0;
    const int level = props.value("difficulty_level", 5);
    if (ImGui::BeginCombo("Mode", manual ? "Manual" : std::format("Diff {}", level).c_str())) {
        if (ImGui::Selectable("Manual", manual)) change(), props["spawn_mode"] = 0;
        for (int i = 1; i <= levels; ++i)
            if (ImGui::Selectable(std::format("Diff {}", i).c_str(), !manual && level == i))
                change(), props["spawn_mode"] = 1, props["difficulty_level"] = i;
        ImGui::EndCombo();
    }
    // Time between waves (_init_time_box): the presets, minutes.
    const float minutes = props.value("time_to_spawn_minutes", 3.0f);
    if (ImGui::BeginCombo("Every", std::format("{:g} min", minutes).c_str())) {
        for (const float m : kTimePresets)
            if (ImGui::Selectable(std::format("{:g} min", m).c_str(), m == minutes)) change(), props["time_to_spawn_minutes"] = m;
        ImGui::EndCombo();
    }
    // The flow field its mobs follow (_refresh_fields): the level's fields, and the one it names.
    const std::string field = props.value("selected_field", std::string(kCommandField));
    if (ImGui::BeginCombo("Field", field.c_str())) {
        std::vector<std::string> names = flowFieldNames();
        if (std::find(names.begin(), names.end(), field) == names.end()) names.insert(names.begin(), field);
        for (const std::string& n : names)
            if (ImGui::Selectable(n.c_str(), n == field)) change(), props["selected_field"] = n;
        ImGui::EndCombo();
    }
    // Manual mode's mob (archetype_id), also a weightless row's.
    const std::string archetype = props.value("archetype_id", std::string("zombie_grunt"));
    if (ImGui::BeginCombo("Archetype", archetype.c_str())) {
        for (const MobArchetype& m : mobArchetypes())
            if (ImGui::Selectable(m.id.c_str(), m.id == archetype)) change(), props["archetype_id"] = m.id;
        ImGui::EndCombo();
    }
    float interval = props.value("spawn_interval", 0.1f);
    if (ImGui::DragFloat("Interval", &interval, 0.01f, 0.0f, 5.0f, "%.2f s")) change(), props["spawn_interval"] = interval;
    ImGui::SetItemTooltip("Seconds between the mobs of a wave (spawn_interval).");
    bool onStart = props.value("spawn_on_start", false);
    if (ImGui::Checkbox("Wave at start", &onStart)) change(), props["spawn_on_start"] = onStart;
    return changed;
}

// The running spawner at the selection (the editor knows the entry; the live entity stands there).
EntityId liveSpawner(Scene& scene, const glm::vec3& at) {
    EntityId best = kNoEntity;
    float bestDist = 1.0f;
    scene.registry.each<Spawner, Transform>([&](EntityId e, Spawner&, Transform& t) {
        const float d = glm::length(glm::vec2(t.position.x - at.x, t.position.z - at.z));
        if (d < bestDist) bestDist = d, best = e;
    });
    return best;
}

// The difficulty table back to its file (the source tree's when known, and the build's copy).
void saveDifficulties(std::string& message) {
    const std::filesystem::path src = sourceAssets();
    for (const std::filesystem::path& path : {src.empty() ? std::filesystem::path() : src / "data" / "spawner_difficulty.csv",
                                             std::filesystem::path(kSpawnerDifficultyTable)}) {
        if (path.empty()) continue;
        DataTable t;
        std::string error;
        if (!t.load(path.string(), error)) return void(message = error);
        for (const SpawnerDifficulty& d : spawnerDifficulties()) {
            int row = t.findRow(std::to_string(d.level));
            if (row < 0) row = t.addRow(std::to_string(d.level));
            t.setFloat(row, "spawn_delay", d.spawnDelay);
            t.setInt(row, "quantity", d.quantity);
            for (const auto& [id, w] : d.ratios) {
                t.addColumn(id, "0");
                t.setFloat(row, id, w);
            }
        }
        if (!t.save(path.string(), error)) return void(message = error);
    }
    message = "saved spawner_difficulty.csv";
}

// The wave a difficulty sends, editable (the table in memory; Save writes it).
void waveEditor(int level) {
    SpawnerDifficulty* d = spawnerDifficulty(level);
    if (!d) return void(ImGui::TextDisabled("No difficulty table"));
    ImGui::SeparatorText(std::format("Wave: Diff {}", d->level).c_str());
    ImGui::DragFloat("Spawn delay", &d->spawnDelay, 1.0f, 0.0f, 600.0f, "%.0f s");
    ImGui::DragInt("Quantity", &d->quantity, 0.2f, 0, 200);
    float total = 0.0f;
    for (const auto& [id, w] : d->ratios) total += w;
    for (auto& [id, w] : d->ratios) {
        const float share = total > 0.0f ? w / total * 100.0f : 0.0f;
        ImGui::SliderFloat(id.c_str(), &w, 0.0f, 1.0f, std::format("%.2f ({:.0f}%%)", share).c_str());
    }
    static std::string message;
    if (ImGui::Button("Save table")) saveDifficulties(message);
    if (!message.empty()) ImGui::SameLine(), ImGui::TextDisabled("%s", message.c_str());
}

// Quick Edit's Spawner panel: beside the selected spawner, its live state and its wave.
void spawnerOverlay(Editor& ed) {
    const nlohmann::ordered_json* entry = ed.selectedEntry();
    if (!entry || !isSpawner(*entry)) return void(ImGui::TextDisabled("Select a spawner"));
    const glm::vec4 sel = ed.selectionPos();
    const glm::vec3 at(sel.x, sel.y, sel.z);
    if (!ImGui::IsWindowDocked()) { // it follows the spawner on the screen, a little to its right
        const ImVec2 size = ImGui::GetIO().DisplaySize;
        glm::vec2 p;
        if (projectToCanvas(ed.viewCamera(), {0.0f, 0.0f, size.x, size.y}, at + glm::vec3(0.0f, 1.0f, 0.0f), p))
            ImGui::SetWindowPos(ImVec2(p.x + 32.0f, p.y - 60.0f), ImGuiCond_Always);
    }
    ImGui::Text("%s", entry->value("name", std::string("Spawner")).c_str());
    Scene& scene = ed.scene();
    Spawner* sp = nullptr;
    const EntityId e = liveSpawner(scene, at);
    if (e != kNoEntity) sp = scene.registry.get<Spawner>(e);
    if (sp) {
        const int secs = static_cast<int>(std::max(0.0f, sp->period - sp->timer));
        ImGui::Text("Next: %d:%02d", secs / 60, secs % 60); // TimerLabel
        const cb::Health* hp = scene.registry.get<cb::Health>(e);
        const char* status = hp && hp->dead ? "Destroyed" : sp->enabled ? "Online" : "Offline";
        ImGui::Text("Status: %s", status); // InfoLabel
        ImGui::Text("Queue: %d", static_cast<int>(sp->queue.size()));
        if (ImGui::Button("spawn now")) spawnNow(*sp);
        ImGui::SameLine();
    } else {
        ImGui::TextDisabled("Not running");
    }
    if (ImGui::Button("debug field")) { // the field its mobs follow, in the flow field view
        const nlohmann::ordered_json props = entry->value("props", nlohmann::ordered_json::object());
        cvars().set("ff_debug_field", props.value("selected_field", std::string(kCommandField)));
        cvars().set("ff_debug", "1");
    }
    const nlohmann::ordered_json props = entry->value("props", nlohmann::ordered_json::object());
    if (props.value("spawn_mode", 1) == 0) {
        ImGui::SeparatorText("Wave: Manual");
        ImGui::Text("1 x %s", props.value("archetype_id", std::string("zombie_grunt")).c_str());
    } else {
        waveEditor(props.value("difficulty_level", 5));
    }
}
} // namespace

void addSpawnerPanel(EditorLayer& layer) {
    layer.hooks.properties = [prev = std::move(layer.hooks.properties)](nlohmann::ordered_json& entry, const EditContext& ctx) {
        bool changed = prev ? prev(entry, ctx) : false;
        return spawnerProperties(entry, ctx) || changed;
    };
    layer.quickEdit.panels.push_back({"game_spawner", "Spawner", spawnerOverlay});
}

} // namespace squadfare
