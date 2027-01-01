// The Mockup tab's references (mockup.h): the game's things set beside the design at their in-game
// size, in a row. The list here; the row is drawn by mockupReferencesRender during the view's render.
#include "mockup_state.h"

#include <dangine/editor/editor.h>
#include <dangine/editor/mockup.h>
#include <dangine/look_references.h>
#include <dangine/prefab_look.h>
#include <dangine/scene.h>

#include <imgui.h>
#include <imgui_stdlib.h>

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <format>
#include <map>

namespace dangine {

namespace {

using namespace mockup;

constexpr float kGap = 0.4f; // metres between things in the row

bool has(const design::Reference& r, std::string_view source, std::string_view folder, std::string_view name) {
    return r.source == source && r.name == name && (source != "look" || r.folder == folder);
}

void add(std::string source, std::string folder, std::string name) {
    State& s = st();
    for (const design::Reference& r : s.doc.references)
        if (has(r, source, folder, name)) return;
    s.doc.references.push_back({std::move(source), std::move(folder), std::move(name)});
    changed();
}

// The look a reference draws: a prefab's (a small box when it does not say) or a reference look's.
PrefabLook lookOf(Renderer& r, const Scene& scene, const design::Reference& ref, bool& known) {
    known = true;
    if (ref.source == "look") {
        if (const LookReference* l = findLookReference(ref.folder, ref.name); l && l->look) return l->look(r);
    } else if (scene.prefabs.look) {
        PrefabLook look = scene.prefabs.look(ref.name);
        if (!look.parts.empty()) return look;
    }
    known = false;
    PrefabLook box;
    box.parts.push_back({.kind = PrefabLook::Kind::Shape, .shape = "box", .size = glm::vec3(0.5f), .colour = glm::vec3(0.6f)});
    return box;
}

// Brings the reference's model in as a part to size ("Edit"), linked back to it when the game's reference
// looks can take the change (Apply to game, mockup.cpp).
void bringIn(const design::Reference& ref, const PrefabLook::Part& model) {
    addPart(design::Shape::Model);
    design::Part& p = *selectedPart();
    p.model = model.path;
    p.scale = model.size;
    p.name = ref.name;
    if (ref.source == "look") p.linkFolder = ref.folder, p.linkName = ref.name;
}

} // namespace

void mockupReferencesPanel(Scene* scene) {
    State& s = st();
    ImGui::TextDisabled("Not editable: as big as in the game");
    if (!s.doc.references.empty()) {
        ImGui::SeparatorText("In the row");
        int remove = -1;
        for (int i = 0; i < static_cast<int>(s.doc.references.size()); ++i) {
            design::Reference& r = s.doc.references[static_cast<std::size_t>(i)];
            ImGui::PushID(i);
            bool shown = !r.hidden;
            if (ImGui::Checkbox("##shown", &shown)) r.hidden = !shown, changed();
            ImGui::SameLine();
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 3.5f);
            if (ImGui::DragFloat("##yaw", &r.yawDeg, 1.0f, -360.0f, 360.0f, "%.0f deg")) changed();
            ImGui::SetItemTooltip("Turned (degrees)");
            ImGui::SameLine();
            if (ImGui::SmallButton("x")) remove = i;
            ImGui::SameLine();
            if (scene && scene->renderer) { // one with a model can be brought in to size
                bool known = false;
                const PrefabLook look = lookOf(*scene->renderer, *scene, r, known);
                const auto model = std::ranges::find_if(look.parts, [](const PrefabLook::Part& p) { return p.kind == PrefabLook::Kind::Model && !p.path.empty(); });
                if (known && model != look.parts.end()) {
                    if (ImGui::SmallButton("Edit")) bringIn(r, *model);
                    ImGui::SetItemTooltip("Bring its model in as a part to size; Apply to game (the Part panel) sends the size back");
                    ImGui::SameLine();
                }
            }
            if (r.source == "look") ImGui::PushStyleColor(ImGuiCol_Text, editorGameColour());
            ImGui::TextUnformatted(r.name.c_str());
            if (r.source == "look") ImGui::PopStyleColor();
            ImGui::SameLine();
            ImGui::TextDisabled("%s", r.folder.c_str());
            if (i < static_cast<int>(s.refRow.size()) && !s.refRow[static_cast<std::size_t>(i)].known)
                ImGui::SetItemTooltip("Not found in this game now: a box stands in");
            ImGui::PopID();
        }
        if (remove >= 0) s.doc.references.erase(s.doc.references.begin() + remove), changed();
        if (ImGui::SmallButton("Clear")) s.doc.references.clear(), changed();
    }
    ImGui::SeparatorText("Add");
    if (!scene) return ImGui::TextDisabled("Load a level: the references come from the running game.");
    static std::string filter;
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputTextWithHint("##ref_filter", "filter", &filter);
    const auto shownByFilter = [&](std::string_view name) { return filter.empty() || name.find(filter) != std::string_view::npos; };
    ImGui::BeginChild("##ref_add", ImVec2(0, 0), ImGuiChildFlags_Borders);
    // The game's reference looks (agents, projectiles...), in its colour, then its prefabs by folder.
    std::map<std::string, std::vector<const LookReference*>> looks;
    for (const LookReference& l : lookReferences())
        if (shownByFilter(l.name)) looks[l.folder].push_back(&l);
    for (const auto& [folder, list] : looks) {
        ImGui::PushStyleColor(ImGuiCol_Text, editorGameColour());
        const bool open = ImGui::TreeNodeEx(folder.c_str(), filter.empty() ? 0 : ImGuiTreeNodeFlags_DefaultOpen);
        ImGui::PopStyleColor();
        if (!open) continue;
        for (const LookReference* l : list) {
            const bool in = std::ranges::any_of(s.doc.references, [&](const design::Reference& r) { return has(r, "look", l->folder, l->name); });
            if (ImGui::Selectable(std::format("{}##look", l->name).c_str(), in)) add("look", l->folder, l->name);
        }
        ImGui::TreePop();
    }
    std::map<std::string, std::vector<std::string>> prefabs;
    if (scene->prefabs.names)
        for (const std::string_view kind : scene->prefabs.names())
            if (!scene->prefabs.isEngine(kind) && shownByFilter(kind)) prefabs[std::string(scene->prefabs.groupOf(kind))].emplace_back(kind);
    for (const auto& [group, kinds] : prefabs) {
        if (!ImGui::TreeNodeEx(std::format("{}##prefabs", group).c_str(), filter.empty() ? 0 : ImGuiTreeNodeFlags_DefaultOpen)) continue;
        for (const std::string& kind : kinds) {
            const bool in = std::ranges::any_of(s.doc.references, [&](const design::Reference& r) { return has(r, "prefab", "", kind); });
            if (ImGui::Selectable(std::format("{}##prefab", kind).c_str(), in)) add("prefab", group, kind);
        }
        ImGui::TreePop();
    }
    if (looks.empty() && prefabs.empty()) ImGui::TextDisabled(filter.empty() ? "This game gives no looks yet" : "None match");
    ImGui::EndChild();
}

void mockupReferencesRender(Renderer& r, Scene& scene, Scene& own, float startX) {
    State& s = st();
    s.refRow.assign(s.doc.references.size(), {});
    std::vector<std::string> spawnKeys(s.doc.references.size()); // those the game spawns into the view's own scene
    float x = startX + kGap;
    for (std::size_t i = 0; i < s.doc.references.size(); ++i) {
        const design::Reference& ref = s.doc.references[i];
        if (ref.hidden) continue;
        bool known = false;
        const PrefabLook look = lookOf(r, scene, ref, known);
        const std::vector<LookMesh> meshes = lookMeshes(r, scene.assets, look, false);
        const std::vector<LookSprite> sprites = lookSprites(r, scene.assets, look);
        // Its bounds once turned, to space the row.
        const glm::mat4 turn = glm::rotate(glm::mat4(1.0f), glm::radians(ref.yawDeg), {0.0f, 1.0f, 0.0f});
        glm::vec3 lo(1e9f), hi(-1e9f);
        const auto grow = [&](const glm::mat4& m, glm::vec3 a, glm::vec3 b) {
            for (int c = 0; c < 8; ++c) {
                const glm::vec3 p((c & 1) ? b.x : a.x, (c & 2) ? b.y : a.y, (c & 4) ? b.z : a.z);
                const glm::vec3 w(turn * m * glm::vec4(p, 1.0f));
                lo = glm::min(lo, w), hi = glm::max(hi, w);
            }
        };
        for (const LookMesh& m : meshes) grow(m.local, m.boundsMin, m.boundsMax);
        for (const LookSprite& sp : sprites) // a camera-facing card turns: as wide as it is any way round
            grow(glm::mat4(1.0f), sp.offset + glm::vec3(-sp.size.x * 0.5f, sp.lift, -sp.size.x * 0.5f),
                 sp.offset + glm::vec3(sp.size.x * 0.5f, sp.lift + sp.size.y, sp.size.x * 0.5f));
        if (lo.x > hi.x) lo = hi = glm::vec3(0.0f);
        const glm::vec3 at(x - lo.x, 0.0f, 0.0f);
        s.refRow[i] = {at, hi - lo, known};
        x += (hi.x - lo.x) + kGap;
        if (const LookReference* l = ref.source == "look" ? findLookReference(ref.folder, ref.name) : nullptr; l && l->spawn) {
            spawnKeys[i] = std::format("{}/{} {:.3f} {:.3f}", ref.folder, ref.name, at.x, ref.yawDeg);
            continue; // drawn by renderSystem as a live entity
        }
        const glm::mat4 place = glm::translate(glm::mat4(1.0f), at) * turn;
        for (const LookMesh& m : meshes) r.world().drawMesh(m.mesh, m.texture ? m.texture : s.bench.white(), place * m.local, glm::vec4(m.colour, 1.0f));
        for (const LookSprite& sp : sprites) {
            SpriteStyle style;
            style.facing = sp.facing, style.lift = sp.lift, style.depthOffset = sp.depthOffset;
            r.sprites().drawSprite(sp.texture, glm::vec3(place * glm::vec4(sp.offset, 1.0f)), sp.size, sp.uv, glm::vec4(sp.colour, 1.0f), style);
        }
    }
    syncSpawned(own, spawnKeys, [&](std::size_t i) {
        const design::Reference& ref = s.doc.references[i];
        const LookReference* l = findLookReference(ref.folder, ref.name);
        return l && l->spawn ? l->spawn(own, s.refRow[i].at, ref.yawDeg) : kNoEntity;
    });
}

} // namespace dangine
