#include "editor/weapons_tab.h"

#include "editor/game_preview.h"

#include "guns/gun.h"

#include <dangine/assets.h>
#include <dangine/components.h>
#include <dangine/console.h>
#include <dangine/data_tables.h>
#include <dangine/editor/asset_pickers.h>
#include <dangine/editor/bench.h>
#include <dangine/editor/data_tables_window.h>
#include <dangine/editor/editor.h>
#include <dangine/editor/scale_field.h>
#include <dangine/editor/studio_workspace.h>
#include <dangine/particles/effect.h>
#include <dangine/prefab_files.h>
#include <dangine/scene.h>

#include <imgui.h>
#include <imgui_internal.h> // DockBuilder
#include <imgui_stdlib.h>

#include <glm/gtc/matrix_transform.hpp>

#include <format>
#include <string>
#include <vector>

namespace squadfare {

using namespace dangine;

namespace {

constexpr int kGrip = 0, kMuzzle = 1; // the points, in this order

struct State {
    std::string open;           // the gun's id ("" none)
    Gun edit;                   // it as edited: its look and links
    std::vector<BenchPoint> points{{.name = "grip"}, {.name = "muzzle"}}; // edit.grip, edit.muzzle while editing
    bool dirty = false;
    std::string message;
    Bench bench;
    EntityId shown = kNoEntity; // the gun's model in the bench's scene
    Scene* shownIn = nullptr;
};
State& st() {
    static State s;
    return s;
}

BenchPoint toPoint(const char* name, const GunPoint& p) {
    return {.name = name, .position = p.position, .pitchDeg = p.rotation.x, .yawDeg = p.rotation.y, .rollDeg = p.rotation.z};
}
GunPoint fromPoint(const BenchPoint& p) { return {.position = p.position, .rotation = {p.pitchDeg, p.yawDeg, p.rollDeg}}; }

void openGun(const std::string& id) {
    State& s = st();
    if (s.dirty) reloadGunKinds(); // the unsaved edit the running game held goes back to the file
    s.open.clear(), s.edit = {}, s.dirty = false, s.message.clear();
    for (const Gun& g : gunKinds())
        if (g.id == id) s.open = id, s.edit = g;
    s.points = {toPoint("grip", s.edit.grip), toPoint("muzzle", s.edit.muzzle)};
    s.bench.selectedPoint = kMuzzle;
}

// The look and links edited here onto the gun as it is now: its other values may have been edited in the tables since.
Gun editedGun() {
    const State& s = st();
    Gun gun = s.edit;
    for (const Gun& g : gunKinds())
        if (g.id == s.open) gun = g;
    gun.model = s.edit.model, gun.scale = s.edit.scale, gun.projectile = s.edit.projectile, gun.muzzleEffect = s.edit.muzzleEffect;
    gun.grip = fromPoint(s.points[kGrip]), gun.muzzle = fromPoint(s.points[kMuzzle]);
    return gun;
}

bool save() {
    State& s = st();
    if (s.open.empty() || !saveGun(editedGun(), s.message)) return false; // the game's guns take it at once
    s.dirty = false;
    return true;
}

// The ids of a table's rows (the projectiles).
std::vector<std::string> rowIds(const char* table) {
    std::vector<std::string> ids;
    if (const DataTable* t = dataTable(table))
        for (int row = 0; row < t->rowCount(); ++row)
            if (std::string id = t->getString(row, "id"); !id.empty()) ids.push_back(std::move(id));
    return ids;
}

// A combo over `names` with "(none)" first; true when it changed `value`.
bool pickName(const char* label, std::string& value, const std::vector<std::string>& names) {
    bool changed = false;
    if (ImGui::BeginCombo(label, value.empty() ? "(none)" : value.c_str())) {
        if (ImGui::Selectable("(none)", value.empty())) value.clear(), changed = true;
        for (const std::string& n : names)
            if (ImGui::Selectable(n.c_str(), n == value)) value = n, changed = true;
        ImGui::EndCombo();
    }
    return changed;
}

// The gun's model in the bench's scene, at its scale; the points in the model's space (before the scale).
void hookBench() {
    static bool done = false;
    if (done) return;
    done = true;
    Bench& b = st().bench;
    b.view.iso = false, b.view.distance = 1.6f, b.view.target = {0.0f, 0.1f, 0.0f};
    b.gridCells = 4, b.snap = 0.0f;
    b.hooks.beforeDraw = [](Renderer& r, Scene& own, Scene*, const Camera&) {
        State& s = st();
        Registry& reg = own.registry;
        if (s.shownIn != &own) s.shownIn = &own, s.shown = kNoEntity; // a new scene (a new renderer)
        if (s.shown == kNoEntity) {
            s.shown = reg.create();
            reg.add<Transform>(s.shown, {});
            reg.add<ModelVisual>(s.shown, {});
        }
        ModelVisual& mv = *reg.get<ModelVisual>(s.shown);
        mv.model = s.open.empty() || s.edit.model.empty() ? nullptr : own.assets.model(r, s.edit.model);
        reg.get<Transform>(s.shown)->scale = glm::vec3(s.edit.scale);
        s.bench.points = s.open.empty() ? nullptr : &s.points;
        s.bench.pointsSpace = glm::scale(glm::mat4(1.0f), glm::vec3(s.edit.scale));
    };
    b.hooks.changed = [] { st().dirty = true; };
}

void listPanel() {
    State& s = st();
    ImGui::PushStyleColor(ImGuiCol_Text, editorGameColour());
    ImGui::TextUnformatted("Squadfare's guns");
    ImGui::PopStyleColor();
    if (s.dirty) ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.3f, 1.0f), "%s has unsaved changes", s.open.c_str());
    ImGui::BeginChild("##guns", ImVec2(0, 0), ImGuiChildFlags_Borders);
    for (const Gun& g : gunKinds())
        if (ImGui::Selectable(std::format("{}  {}##{}", g.slot, g.name, g.id).c_str(), g.id == s.open) && g.id != s.open) openGun(g.id);
    if (gunKinds().empty()) ImGui::TextDisabled("No guns in assets/prefabs/guns");
    ImGui::EndChild();
}

void viewPanel(Renderer* r) {
    hookBench();
    st().bench.viewPanel(r, "##weapons");
}

void gunPanel() {
    State& s = st();
    if (s.open.empty()) return ImGui::TextDisabled("Pick a gun in the list.");
    const auto edited = [&](bool b) {
        if (b) s.dirty = true;
        return b;
    };
    ImGui::BeginDisabled(!s.dirty);
    if (ImGui::Button("Save")) save();
    ImGui::SameLine();
    if (ImGui::Button("Revert")) openGun(s.open);
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::TextDisabled("%s%s", prefabFilePath(s.open).c_str(), s.dirty ? " *" : "");
    if (!s.message.empty()) ImGui::TextWrapped("%s", s.message.c_str());
    ImGui::PushItemWidth(-ImGui::GetFontSize() * 7.0f);
    ImGui::SeparatorText("Model");
    if (ImGui::Button("File...")) ImGui::OpenPopup("##gun_model");
    ImGui::SameLine();
    ImGui::TextUnformatted(s.edit.model.empty() ? "(none)" : s.edit.model.c_str());
    if (ImGui::BeginPopup("##gun_model")) {
        if (const std::string path = pickModelFile(); !path.empty()) s.edit.model = path, s.dirty = true, ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    glm::vec3 scale(s.edit.scale);
    if (edited(scaleField("scale", scale, 0.01f, 0.05f, 20.0f))) s.edit.scale = scale.x;
    ImGui::SetItemTooltip("The model's size in the hand and on the floor (one number: X, Y and Z stay together)");
    ImGui::SeparatorText("Links");
    edited(pickName("projectile", s.edit.projectile, rowIds("projectiles")));
    ImGui::SetItemTooltip("What fire mode \"projectile\" launches (assets/prefabs/projectiles)");
    edited(pickName("muzzle effect", s.edit.muzzleEffect, particles::effectNames()));
    ImGui::SetItemTooltip("A particle effect (assets/effects) on each shot, at the muzzle (played from step 8 of the plan)");
    ImGui::SeparatorText("Points");
    ImGui::TextDisabled("In the model's space, before its scale. Click one in the view to pick it, drag to move it.");
    for (int i = 0; i < static_cast<int>(s.points.size()); ++i) {
        BenchPoint& p = s.points[static_cast<std::size_t>(i)];
        const bool picked = s.bench.selectedPoint == i;
        if (ImGui::Selectable(std::format("{}##pt{}", p.name, i).c_str(), picked)) s.bench.selectedPoint = i;
        ImGui::SetItemTooltip(i == kGrip ? "Where the hand holds the gun" : "Where shots leave: along its forward (orange), a projectile's up its up (green)");
        if (picked) edited(benchPointFields(p, 0.002f));
    }
    ImGui::PopItemWidth();
    // Another component of the gun's file, and one of its projectile's: their tables' forms, live in the
    // running game, saved by their own Save.
    if (ImGui::CollapsingHeader("Aim (recoil)")) dataTablesRowForm("guns", s.open, "GunAim.");
    if (!s.edit.projectile.empty() && ImGui::CollapsingHeader(std::format("Projectile look: {}###proj_look", s.edit.projectile).c_str()))
        dataTablesRowForm("projectiles", s.edit.projectile, "ProjectileLook.");
}

// The open gun in the player's hand in the tab's running game (sf_weapon <id>): on a pick, and again
// once the game is up after a launch (until the level answers, it is sent each frame). An edit shows
// in the game as it is made (previewGun: the grip, the muzzle, the model...), saved or not.
void syncHeldGun() {
    static std::string held; // what the game said it holds
    if (!studioTabGameRunning()) return held.clear();
    State& s = st();
    const std::string& open = s.open;
    if (s.dirty) {
        previewGun(editedGun());
    }
    if (open.empty() || open == held) return;
    const std::string reply = console().exec("sf_weapon " + open);
    if (!reply.starts_with("unknown")) held = open; // the level answered ("slot name", or no such gun in its loadout)
}

void workspace(ImGuiViewport* vp, Renderer* renderer) {
    syncHeldGun();
    static bool checked = false;
    studioDock(vp, "studio_weapons2", checked, [](ImGuiID dock) {
        ImGuiID centre = dock;
        const ImGuiID left = ImGui::DockBuilderSplitNode(centre, ImGuiDir_Left, 0.16f, nullptr, &centre);
        ImGuiID right = ImGui::DockBuilderSplitNode(centre, ImGuiDir_Right, 0.3f, nullptr, &centre);
        const ImGuiID below = ImGui::DockBuilderSplitNode(right, ImGuiDir_Down, 0.5f, nullptr, &right);
        ImGui::DockBuilderDockWindow("Guns###wp_list", left);
        ImGui::DockBuilderDockWindow("View###wp_view", centre);
        ImGui::DockBuilderDockWindow("Gun###wp_gun", right);
        ImGui::DockBuilderDockWindow("Preview###wp_preview", below); // the game itself (game_preview.h)
    });
    studioPanel("Guns###wp_list", listPanel);
    studioPanel("View###wp_view", [renderer] { viewPanel(renderer); }, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    studioPanel("Gun###wp_gun", gunPanel);
    studioPanel("Preview###wp_preview", [] { // its settings folded above, the game view below
        if (ImGui::CollapsingHeader("Preview settings")) previewSettings("weapons");
        previewGamePanel("weapons");
    }, kPreviewFlags);
}

std::string describe() {
    const State& s = st();
    if (s.open.empty()) return "no gun open\n";
    std::string out = std::format("gun {}{}: model {}, scale {}, projectile {}, muzzle effect {}\n", s.open, s.dirty ? " (not saved)" : "",
                                  s.edit.model.empty() ? "-" : s.edit.model, s.edit.scale, s.edit.projectile.empty() ? "-" : s.edit.projectile,
                                  s.edit.muzzleEffect.empty() ? "-" : s.edit.muzzleEffect);
    for (int i = 0; i < static_cast<int>(s.points.size()); ++i) {
        const BenchPoint& p = s.points[static_cast<std::size_t>(i)];
        out += std::format("{}{} at {:.3f} {:.3f} {:.3f}, rot {:.0f} {:.0f} {:.0f}\n", s.bench.selectedPoint == i ? "> " : "  ", p.name, p.position.x,
                           p.position.y, p.position.z, p.pitchDeg, p.yawDeg, p.rollDeg);
    }
    const Bench::Shown& sh = s.bench.shown();
    out += std::format("bench {} x {}, {} renders\n", sh.targetSize.x, sh.targetSize.y, sh.renders);
    if (!s.message.empty()) out += s.message + "\n";
    return out;
}

} // namespace

void registerWeaponsTab() {
    setStudioWorkspace("Weapons", {.workspace = workspace,
                                   .render = [](Renderer& r, Scene* game) {
                                       hookBench();
                                       st().bench.render(r, game);
                                   },
                                   .hint = "Weapons: pick a gun; " + Bench::hint() + "; Save writes assets/prefabs/guns/<id>.json",
                                   .describe = [] { return describe() + "preview: " + previewDescribe("weapons"); },
                                   .game = previewStudioGame("weapons", true)}); // the game on the Preview's Launch button
}

} // namespace squadfare
