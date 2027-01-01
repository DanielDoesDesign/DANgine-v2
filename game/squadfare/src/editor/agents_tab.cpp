#include "editor/agents_tab.h"

#include "editor/agent_slots.h"
#include "editor/game_preview.h"

#include "agents/agent_factory.h"
#include "agents/archetypes.h"
#include "agents/movement/move_rules.h"
#include "agents/visual/agent_visual.h"
#include "agents/visual/visual_config.h"
#include "common/team.h"
#include "agents/player_archetypes.h"

#include <dangine/editor/bench.h>
#include <dangine/editor/composition.h>
#include <dangine/editor/data_tables_window.h>
#include <dangine/editor/editor.h>
#include <dangine/editor/frames.h>
#include <dangine/editor/studio_workspace.h>
#include <dangine/component_shapes.h>
#include <dangine/console.h>
#include <dangine/cvar.h>
#include <dangine/sprites8/sprites8.h>
#include <dangine/data_tables.h>
#include <dangine/occupancy/occupancy.h>
#include <dangine/pixelcam/pixel_camera.h>
#include <dangine/scene.h>

#include <imgui.h>
#include <imgui_internal.h>
#include <imgui_stdlib.h>

#include <algorithm>
#include <format>
#include <string>

namespace squadfare {

using namespace dangine;

namespace {

constexpr const char* kKey = "agents"; // its preview settings in editor_settings.json (game_preview.h)

struct State {
    Bench bench;
    std::string built;        // what the bench's agent was built from: the subject, the shared movement, sf_visual
    std::string applied;      // the versions of the files whose values are on it (its archetype's, its look's)
    Scene* shownIn = nullptr; // the bench's scene it stands in (a new renderer makes a new one)
    EntityId shown = kNoEntity;
    Occupancy occ;            // a small grid for the factory's mobs (they claim a cell)
    CompositionPick pick;     // the slot picked in the makeup (its parts in the Inspector, their shapes on the bench)
};

State& st() {
    static State s;
    return s;
}

std::uint64_t tableVersion(const char* name) {
    const DataTable* t = dataTable(name);
    return t ? t->version() : 0;
}

// What the picked agent is built from: a change (another pick, the shared movement, sf_visual) builds it
// again. An edit to its own file does not: applyKey moves on and its values are put on the same agent.
std::string buildKey(const std::string& subject) {
    const CVar* look = cvars().find("sf_visual");
    return std::format("{}|{}|{}", subject, tableVersion("movement"), look ? look->value : "");
}

std::string applyKey() { return std::format("{}|{}|{}", tableVersion("players"), tableVersion("mobs"), tableVersion("visuals")); }

// Its archetype's values (an edit in the Inspector) on the agent already on the bench: the factory's
// own apply (agent_factory.h), so the bench's copy matches a fresh spawn. False: nothing to apply to.
bool applyAgent(Scene& own, EntityId e, const std::string& subject) {
    if (e == kNoEntity || !own.registry.alive(e)) return false;
    if (subject == "player") {
        const PlayerArchetype* arch = findPlayerArchetype("");
        if (!arch) return false;
        const CVar* look = cvars().find("sf_visual");
        applyPlayerArchetype(own, e, *arch);
        setVisualConfig(own.registry, e, agentKitVisual(arch, look ? look->value : ""));
        return true;
    }
    const MobArchetype* m = findMobArchetype(subject);
    if (!m) return false;
    applyMobArchetype(own, e, *m);
    return true;
}

// The picked agent, built by the game's own factory in the bench's scene (the real components, as in
// play; docs/design/AGENTS_TAB.md step 1): the player as spawnPlayerAgent makes it (its archetype, the
// look the game gives it: sf_visual, empty for the three pieces), a mob as spawnMob does. No systems
// run on it but its look's.
EntityId buildAgent(Scene& own, const std::string& subject) {
    State& s = st();
    MoveRules rules;
    std::string error;
    loadMoveRules("agent", rules, error);
    if (subject == "player") {
        const CVar* look = cvars().find("sf_visual");
        return spawnPlayerAgent(own, rules, findPlayerArchetype(""), kPlayerTeam, look ? look->value : "", glm::vec3(0.0f)).id();
    }
    for (const MobArchetype& m : mobArchetypes())
        if (m.id == subject) {
            s.occ.reset({-4.0f, -4.0f}, {4.0f, 4.0f});
            const EntityId e = spawnMob(own, s.occ, m, {0.0f, 0.0f});
            if (Transform* t = own.registry.get<Transform>(e)) t->position = glm::vec3(0.0f); // the grid's cell aside: the bench's middle
            if (PrevPose* p = own.registry.get<PrevPose>(e)) p->position = glm::vec3(0.0f);
            return e;
        }
    return kNoEntity;
}

void hookBench() {
    static bool done = false;
    if (done) return;
    done = true;
    Bench& b = st().bench;
    b.view.iso = false, b.view.distance = 4.0f, b.view.target = {0.0f, 0.8f, 0.0f};
    b.gridCells = 8, b.snap = 0.0f;
    registerOccupancyShapes(); // a mob's ProbedBody, with no level running
    b.hooks.beforeDraw = [](Renderer&, Scene& own, Scene*, const Camera& camera) {
        State& s = st();
        const std::string& subject = previewSubject(kKey);
        if (s.shownIn != &own) s.shownIn = &own, s.shown = kNoEntity, s.built.clear(); // a new scene
        // Its file edited: the new values on the same agent (no rebuild: its animation, facing and the
        // makeup's pick stay).
        if (const std::string key = applyKey(); s.applied != key) {
            s.applied = key;
            if (s.built == buildKey(subject) && !applyAgent(own, s.shown, subject)) s.built.clear(); // gone: build it
        }
        if (const std::string key = buildKey(subject); s.built != key) {
            if (s.shown != kNoEntity && own.registry.alive(s.shown)) own.registry.destroy(s.shown); // its children with it
            own.playerEntity = kNoEntity;
            s.built = key;
            const EntityId was = s.shown;
            s.shown = buildAgent(own, subject);
            // Built again (sf_visual, the shared movement): the same slot stays picked on the new copy; a child's pick goes.
            if (s.pick.entity != kNoEntity && s.pick.entity == was && s.shown != kNoEntity) s.pick.entity = s.shown;
            else s.pick = {};
        }
        s.bench.shapesEntity = s.pick.entity; // the picked slot's shapes (the makeup's pick)
        s.bench.shapesComponents = compositionPickComponents(own, s.pick);
        agentVisualSystem(own, ImGui::GetIO().DeltaTime, camera); // its look: dressed, animated, facing the camera
        // On the texels: the game's smooth sprites stage (B2) does not draw into the bench.
        own.registry.each<SpriteVisual>([](EntityId, SpriteVisual& sv) { sv.smooth = false; });
    };
}

// The archetype `id`'s look in a line: three-piece, or one-piece with its sheet or model.
std::string lookOf(const std::string& id) {
    const VisualConfig c = visualConfigFor(id, "");
    if (c.system == kThreePiece) return "three-piece";
    if (c.system.empty()) return "no visual";
    return !c.protoMesh.empty() ? "one-piece, model " + c.protoMesh : "one-piece, sheet " + c.visualId;
}

// A new archetype from the one picked (the template): its file copied as assets/agents/<id>.json, each
// of its tables' rows (the mob's, its visual) under the new id, written now and added to the live
// tables (their tweaks kept). Then picked, for its sheet to be swapped in the Inspector.
bool newArchetypeFrom(const std::string& from, const std::string& id, std::string& message) {
    if (id.empty() || id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_") != std::string::npos)
        return message = "an id is lower case letters, digits and _", false;
    for (const char* t : {"players", "mobs", "visuals", "movement"})
        if (const DataTable* table = dataTable(t); table && table->findRow(id) >= 0) return message = id + " is taken", false;
    int copied = 0;
    for (const char* t : {"mobs", "visuals"}) {
        DataTable* live = dataTable(t);
        const int row = live ? live->findRow(from) : -1;
        if (row < 0) continue;
        DataTable one = *live; // the new row alone: only its file is written
        for (int r = one.rowCount() - 1; r >= 0; --r)
            if (r != row) one.removeRow(r);
        one.setCell(0, 0, id);
        if (!writeDataTable(t, one, message)) return false;
        live->duplicateRow(row, id);
        ++copied;
    }
    if (copied == 0) return message = from + " has no file to copy", false;
    message = std::format("made assets/agents/{}.json from {}", id, from);
    return true;
}

// The agents: every archetype, a file each in assets/agents (the player's, each mob's), as the source's
// .tres. A pick is the preview's subject: on the bench in its look, swapped into the running game (no
// reload), its fields in the Inspector.
void listPanel() {
    const std::string& subject = previewSubject(kKey);
    ImGui::PushStyleColor(ImGuiCol_Text, editorGameColour());
    ImGui::TextUnformatted("Squadfare's agents");
    ImGui::PopStyleColor();
    // A new mob archetype from the picked one (the template): its file copied, then its sheet swapped.
    static std::string newId, status;
    const bool mob = findMobArchetype(subject) != nullptr;
    ImGui::BeginDisabled(!mob);
    if (ImGui::Button("New from picked...")) newId = subject + "_copy", status.clear(), ImGui::OpenPopup("##new_agent");
    ImGui::EndDisabled();
    ImGui::SetItemTooltip(mob ? "A new mob archetype: a copy of %s's file under a new id, then swap its look in the Inspector"
                              : "Pick a mob to copy it as a new archetype", subject.c_str());
    if (!status.empty()) ImGui::SameLine(), ImGui::TextDisabled("%s", status.c_str());
    if (ImGui::BeginPopup("##new_agent")) {
        ImGui::Text("A new archetype from %s", subject.c_str());
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14.0f);
        const bool enter = ImGui::InputText("id", &newId, ImGuiInputTextFlags_EnterReturnsTrue);
        if (ImGui::Button("Create") || enter) {
            if (newArchetypeFrom(subject, newId, status)) previewSetSubject(kKey, newId), ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
        if (!status.empty()) ImGui::TextDisabled("%s", status.c_str());
        ImGui::EndPopup();
    }
    ImGui::BeginChild("##agents", ImVec2(0, 0), ImGuiChildFlags_Borders);
    const auto item = [&](const std::string& label, const std::string& id, const std::string& tip) {
        if (ImGui::Selectable(label.c_str(), id == subject)) previewSetSubject(kKey, id);
        ImGui::SetItemTooltip("%s", tip.c_str());
    };
    for (const PlayerArchetype& p : playerArchetypes()) item(p.id + " (player)", "player", "The player's archetype: possessed in the game");
    for (const MobArchetype& m : mobArchetypes())
        item(m.id, m.id, std::format("brain {}, look: {} (no brain in the preview: it stands)", m.brain, lookOf(m.id)));
    ImGui::EndChild();
}

// The picked agent's file as fields (its table's row form: an edit shows in the running game, Save
// writes the file), then what every agent shares (agents/agent.json's movement).
void inspectorPanel() {
    State& s = st();
    const std::string& subject = previewSubject(kKey);
    const PlayerArchetype* player = subject == "player" ? findPlayerArchetype("") : nullptr;
    const std::string file = player ? player->id : subject; // the archetype's file: assets/agents/<file>.json
    // Its look: the file's "visual" (the source's AgentVisualConfig), edited here: the bench builds it again.
    const auto visualForm = [&] {
        ImGui::SeparatorText(std::format("Visual  (\"visual\" in assets/agents/{}.json)", file).c_str());
        ImGui::TextDisabled("three_piece: legs and torso. one_piece: one sheet (visual_id), or one model (proto_mesh) in its place");
        dataTablesRowForm("visuals", file);
    };
    if (s.shownIn && s.pick.entity != kNoEntity && s.shownIn->registry.alive(s.pick.entity)) { // a slot picked in the makeup
        if (ImGui::SmallButton("< The agent's file")) s.pick = {};
        ImGui::SameLine();
        const std::string where = s.pick.slot.empty() ? "a child" : s.pick.slot;
        ImGui::Text("%s", s.pick.component.empty() ? where.c_str() : std::format("{} > {}", where, s.pick.component).c_str());
        // Where its look is swapped: the Visual slot, or its VisualConfig.
        if (s.pick.slot == "Visual" && s.pick.entity == s.shown && (s.pick.component.empty() || s.pick.component == "VisualConfig")) visualForm();
        compositionInspector(*s.shownIn, s.pick);
        return;
    }
    if (player) {
        ImGui::SeparatorText(std::format("{}  (assets/agents/{}.json)", player->id, player->id).c_str()), dataTablesRowForm("players", player->id);
    } else if (subject != "nothing") {
        ImGui::SeparatorText(std::format("{}  (assets/agents/{}.json)", subject, subject).c_str());
        dataTablesRowForm("mobs", subject);
    } else {
        ImGui::TextDisabled("Pick an agent in the list");
        return;
    }
    if (ImGui::CollapsingHeader("Look", ImGuiTreeNodeFlags_DefaultOpen)) visualForm();
    if (ImGui::CollapsingHeader("Movement (every agent: assets/agents/agent.json)")) dataTablesRowForm("movement", "agent");
}

// What the picked agent is made of: its slots (filled in colour, dark when empty) and children.
void makeupPanel() {
    hookBench();
    State& s = st();
    if (!s.shownIn) {
        ImGui::TextDisabled("Pick an agent on the left");
        return;
    }
    if (s.shown != kNoEntity && s.shownIn->registry.alive(s.shown)) ImGui::TextDisabled("Type: %s", agentTypeName(s.shownIn->registry, s.shown).c_str());
    compositionTree(*s.shownIn, s.shown, s.pick);
}

void viewPanel(Renderer* r) {
    hookBench();
    if (previewSubject(kKey) == "nothing") ImGui::TextDisabled("Pick an agent on the left");
    st().bench.viewPanel(r, "##agents");
    if (st().shown != kNoEntity) editor::keepFramesComing(); // its live agent animates: no idling for input (editor/frames.h)
}

void workspace(ImGuiViewport* vp, Renderer* renderer) {
    static bool checked = false;
    studioDock(vp, "studio_agents5", checked, [](ImGuiID dock) {
        ImGuiID centre = dock;
        ImGuiID left = ImGui::DockBuilderSplitNode(centre, ImGuiDir_Left, 0.26f, nullptr, &centre);
        const ImGuiID makeup = ImGui::DockBuilderSplitNode(left, ImGuiDir_Down, 0.75f, nullptr, &left);
        ImGuiID right = ImGui::DockBuilderSplitNode(centre, ImGuiDir_Right, 0.32f, nullptr, &centre);
        const ImGuiID inspector = ImGui::DockBuilderSplitNode(right, ImGuiDir_Up, 0.5f, nullptr, &right);
        ImGui::DockBuilderDockWindow("Agents###ag_list", left);
        ImGui::DockBuilderDockWindow("Makeup###ag_makeup", makeup);        // what it is made of
        ImGui::DockBuilderDockWindow("Inspector###ag_inspect", inspector); // the picked slot, or the agent's file
        ImGui::DockBuilderDockWindow("View###ag_view", centre);         // the bench: the agent inspected
        ImGui::DockBuilderDockWindow("Preview###ag_preview", right);    // the game itself, on its button
    });
    studioPanel("Agents###ag_list", listPanel);
    studioPanel("Makeup###ag_makeup", makeupPanel);
    studioPanel("Inspector###ag_inspect", inspectorPanel);
    studioPanel("View###ag_view", [renderer] { viewPanel(renderer); }, kPreviewFlags);
    studioPanel("Preview###ag_preview", [] { // its settings folded above, the game view below
        if (ImGui::CollapsingHeader("Preview settings")) previewSettings(kKey);
        previewGamePanel(kKey);
    }, kPreviewFlags);
}

std::string describe() {
    const State& s = st();
    const Bench::Shown& sh = s.bench.shown();
    const bool built = s.shownIn && s.shown != kNoEntity && s.shownIn->registry.alive(s.shown);
    std::string what;
    if (built) {
        const Registry& reg = s.shownIn->registry;
        const Transform* t = reg.get<Transform>(s.shown);
        what = std::format(": entity {} at ({:.2f}, {:.2f}, {:.2f}), sprite {}, the bench's renderer {}", s.shown, t ? t->position.x : 0.0f,
                           t ? t->position.y : 0.0f, t ? t->position.z : 0.0f, reg.has<sprites8::Sprite8>(s.shown) ? "yes" : "no",
                           s.shownIn->renderer ? "yes" : "no");
    }
    std::string shapes;
    const std::vector<std::string> picked = built ? compositionPickComponents(*s.shownIn, s.pick) : std::vector<std::string>{};
    if (built)
        for (const ShapesOf& c : componentShapesOf(s.shownIn->registry, s.shown))
            shapes += std::format("{}{} ({}{})", shapes.empty() ? "" : ", ", c.name, c.shapes.size(),
                                  s.pick.entity == s.shown && std::ranges::find(picked, c.name) != picked.end() ? ", picked: drawn" : "");
    // The texels: the bench's and the game's pixel camera's (they should match: 64 a metre at pc_res_scale 1).
    std::string texels = sh.pixels ? std::format("bench texel {:.2f} mm, {:.1f} x {:.1f} shown, frame {} x {}, view {:.2f} m high",
                                                 sh.pixelView.texel * 1000.0f, sh.pixelView.shown.x, sh.pixelView.shown.y, sh.pixelView.internal.x,
                                                 sh.pixelView.internal.y, s.bench.view.orthoHeight)
                                   : std::string("bench sharp (no texels)");
    if (const pixelcam::PixelCamera* pc = pixelcam::PixelCamera::attached(); pc && pc->internalSize().y > 0)
        texels += std::format("; game texel {:.2f} mm, {:.1f} x {:.1f} shown, frame {} x {}, {:.2f} m high, zoom {:.2f}",
                              pc->orthoHeight() / std::max(pc->shownTexels().y, 1.0f) * 1000.0f, pc->shownTexels().x, pc->shownTexels().y,
                              pc->internalSize().x, pc->internalSize().y, pc->orthoHeight(), pc->zoom());
    else
        texels += "; no game pixel camera";
    return texels + "\n" + std::format("agent {}{}{}; {} mob archetypes, {} player archetypes; bench {} x {}, {} renders\nshapes: {}\npreview: {}\n",
                       previewSubject(kKey), built ? " (built by the factory)" : " (not built)", what, mobArchetypes().size(),
                       playerArchetypes().size(), sh.targetSize.x, sh.targetSize.y, sh.renders, shapes.empty() ? "none" : shapes,
                       previewDescribe(kKey)) +
           (built ? "makeup:\n" + printComposition(*s.shownIn, s.shown) : std::string());
}

} // namespace

void registerAgentsTab() {
    registerAgentSlots();    // the makeup's slots
    registerVisualChoices(); // the Look's dropdowns (visual_config.h)
    console().addCommand("ed_agent_new", "ed_agent_new <from> <id>: a new mob archetype copied from <from> as assets/agents/<id>.json (the Agents tab's New from picked)",
                         [](const Console::Args& a, std::string& out) {
                             if (a.size() < 3) return void(out += "usage: ed_agent_new <from> <id>\n");
                             std::string message;
                             if (!findMobArchetype(a[1])) return void(out += a[1] + " is not a mob archetype\n");
                             if (newArchetypeFrom(a[1], a[2], message)) previewSetSubject(kKey, a[2]);
                             out += message + "\n";
                         });
    console().addCommand("ed_agents", "ed_agents [agent]: the studio's Agents tab: pick an agent (player, or a mob archetype), then what its bench holds and the preview",
                         [](const Console::Args& a, std::string& out) {
                             if (a.size() > 1) previewSetSubject(kKey, a[1]);
                             out += describe();
                         });
    setStudioWorkspace("Agents", {.workspace = workspace,
                                  .render = [](Renderer& r, Scene* game) {
                                      hookBench();
                                      st().bench.render(r, game);
                                  },
                                  .hint = "Agents: pick an agent to inspect on the bench; " + Bench::hint() +
                                          "; Launch game runs it in " + previewLevel(),
                                  .describe = describe,
                                  .game = previewStudioGame(kKey, true)}); // the game on the Preview's Launch button
}

} // namespace squadfare
