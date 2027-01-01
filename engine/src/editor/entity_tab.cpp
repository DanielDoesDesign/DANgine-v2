// The studio's Entity tab (entity_tab.h): the prefabs at the left, the one picked built on a bench, its
// components at the right.
#include <dangine/editor/entity_tab.h>

#include "component_catalogue.h"
#include "entity_tab_ui.h"
#include "open_source.h"

#include <dangine/components.h>
#include <dangine/console.h>
#include <dangine/editor/bench.h>
#include <dangine/editor/bench_inspector.h>
#include <dangine/editor/frames.h>
#include <dangine/editor/studio_workspace.h>
#include <dangine/prefabs.h>
#include <dangine/primitive_prefabs.h>
#include <dangine/probe.h>
#include <dangine/reflect.h>
#include <dangine/scene.h>
#include <dangine/scene_node.h>
#include <dangine/scene_tree.h>
#include <dangine/tweaks.h>

#include <imgui.h>
#include <imgui_internal.h> // DockBuilder
#include <imgui_stdlib.h>

#include <algorithm>
#include <format>
#include <map>
#include <vector>

namespace dangine {

using entitytab::componentHelp;
using entitytab::helpMark;
using entitytab::tooltip;

namespace {

struct State {
    Bench bench;
    BenchPrefabs game;
    Scene* scene = nullptr;     // the bench's, once its prefabs are on it (a new renderer makes a new one)
    std::string kind;           // the prefab picked ("" none)
    bool build = false;         // build it at the next render
    bool frame = false;         // and turn the view to its size (a new pick, not a Reset)
    EntityId root = kNoEntity;  // what was built
    EntityId picked = kNoEntity; // whose components show: the root, or one of its children
    BenchInspector inspector;   // its components' sections; the one clicked has its shapes drawn
    std::string filter;
    std::string message;
};
State& st() {
    static State s;
    return s;
}

std::map<std::string, std::string, std::less<>>& helpTexts() {
    static std::map<std::string, std::string, std::less<>> texts;
    return texts;
}

void addEngineHelp() {
    const std::pair<const char*, const char*> kHelp[] = {
        {"Name", "What kind of thing it is (\"turret\"). Its kind's tweaks and table rows are found by this name."},
        {"Transform", "Where it is, which way it faces and its size. Like a Node3D's transform in Godot."},
        {"SceneNode", "Its parent and children. This is the scene tree: Godot gives it to every node, here it is a component."},
        {"PrevPose", "Where it was last tick, so drawing can blend between ticks and movement looks smooth."},
        {"PickBox", "The box the editor's mouse clicks test against. Not used in play."},
        {"Draw3D", "A shape drawn in 3D (a cube, a cylinder, a building's part). Like a MeshInstance3D in Godot."},
        {"ModelVisual", "A model file drawn in 3D (an OBJ or .vox). Like a MeshInstance3D in Godot."},
        {"SpriteVisual", "A flat picture drawn in the world, facing the camera. Like a Sprite3D in Godot."},
        {"BlobShadow", "The round shadow on the ground under it."},
        {"Tint", "A colour multiplied over what it draws (a team's colour, an enemy's red)."},
        {"LitTint", "How much light falls on it now. Worked out by the lighting, not by hand."},
        {"LightSource", "A light it gives off. Like an OmniLight3D or SpotLight3D in Godot."},
        {"Hidden", "A marker: while it has this, it is not drawn."},
        {"Interactable", "Something the player can use with the interact key: its prompt, its reach, the action it starts."},
        {"AudioListener", "The ears: sounds are heard from here."},
        {"SoundEmitter", "A sound that plays from where it stands."},
        {"StayAwake", "A marker: it never goes to sleep when it is far from the player."},
        {"Intent", "What it wants to do this tick: move, aim, jump, shoot. Keys or a brain write it, the other parts read it."},
        {"Controller", "Who writes its intent: the player's keys, or its brain."},
        {"Movement", "Which movement rules turn its intent into motion."},
        {"AgentBody", "Its physics body: what it walks on and bumps into. Like a CharacterBody3D in Godot."},
        {"ProbedBody", "A cheap body for mobs in numbers: it feels for walls and ground without a physics shape."},
        {"BodyState", "How its body moved last tick: speed, on the ground or not."},
        {"Brain", "Its AI: which brain it runs, and what that decided."},
        {"Navigation", "How it finds its way to a goal."},
        {"Visual", "The id of its look, which the game turns into sprites."},
        {"Health", "Its hit points, now and at most."},
        {"Hurtbox", "Where shots and blows can hit it. Like an Area3D hurtbox in Godot."},
        {"Team", "Which side it is on (0 none)."},
        {"SelfHit", "Whether its own shots can hit it."},
        {"Occupant", "The grid cell it stands on, so two mobs do not share one."},
        {"Collector", "Its pickup bubble: loot inside it flies over."},
        {"Sprite8", "An animated sprite with eight directions, showing the one that matches the camera."},
        {"Vehicle", "A thing to ride: its speed, steering and wheels."},
        {"VehicleRam", "What it does to those it drives into."},
    };
    for (const auto& [name, text] : kHelp) helpTexts().try_emplace(name, text);
}

// How a component shows in the inspector.
enum class Mark { Editable, ReadOnly, NameOnly };
// Asked of the entity, not by name alone: two components can share a short name (the engine's
// Interactable and Squadfare's), and only one of them is reflected.
Mark markOf(const Scene& scene, EntityId e, const ComponentType& c) {
    const TypeInfo* t = findType(c.name);
    if (!t || !t->component || !t->has(scene.registry, e)) return Mark::NameOnly;
    return t->live ? Mark::ReadOnly : Mark::Editable;
}
const char* markName(Mark m) { return m == Mark::Editable ? "editable" : m == Mark::ReadOnly ? "read only" : "name only"; }
const char* markHelp(Mark m) {
    switch (m) {
    case Mark::Editable:
        return "editable: this component is reflected. The code has described its fields to the editor (name, type, range), so the "
               "editor can draw a control for each. It is what @export does in Godot.";
    case Mark::ReadOnly:
        return "read only: its fields are described to the editor, but the game writes them while it runs (a speed, a decision), so "
               "an edit would be overwritten at once.";
    default:
        return "name only: the component is there and works, but its fields have not been described to the editor (it is not "
               "reflected), so it can only be named. Adding it to the reflection list in the code makes it editable.";
    }
}
ImVec4 markColour(Mark m) {
    return m == Mark::Editable ? ImVec4(0.35f, 0.8f, 0.45f, 1.0f) : m == Mark::ReadOnly ? ImVec4(0.4f, 0.65f, 0.95f, 1.0f) : ImVec4(0.6f, 0.6f, 0.6f, 1.0f);
}

std::string componentTip(const ComponentType& c) {
    const std::string help = componentHelp(c.name);
    return (help.empty() ? std::string("No description yet.") : help) + "\n\nIn the code: " + c.full;
}

// The bench made a new scene: the engine's and the game's recipes go on it. The game's first, as in a
// level: Squadfare's buildings start the list.
void usePrefabs(Scene& own) {
    State& s = st();
    if (s.scene == &own) return;
    s.scene = &own;
    s.root = s.picked = kNoEntity;
    if (s.game.add) s.game.add(own);
    addPrimitivePrefabs(own);
    s.build = !s.kind.empty();
}

// The picked prefab made again in the bench's scene, the last one gone with what it put in the world.
void buildPicked(Scene& own) {
    State& s = st();
    s.build = false;
    if (s.root != kNoEntity && own.registry.alive(s.root)) own.registry.destroy(s.root); // its children with it
    own.playerEntity = kNoEntity;
    s.bench.resetCollision(); // a building's box stays behind otherwise
    s.inspector.picked.clear(), s.inspector.before.clear();
    s.root = own.prefabs.create(s.kind, glm::vec3(0.0f));
    s.picked = s.root;
    s.message = s.root == kNoEntity ? "Nothing was built for " + s.kind : "";
    if (s.root == kNoEntity) return;
    applyTweaks(own, s.root); // as a level does after its recipe (levels.cpp)
    if (Transform* t = own.registry.get<Transform>(s.root)) t->position = glm::vec3(0.0f); // a tweaked position is a level's place, not the bench's
    if (PrevPose* p = own.registry.get<PrevPose>(s.root)) p->position = glm::vec3(0.0f);
}

// The view onto the whole of what was built.
void frameBuilt(Scene& own) {
    State& s = st();
    s.frame = false;
    AABB box;
    if (s.root == kNoEntity || !entityTreeBounds(own, s.root, box)) return;
    const glm::vec3 size = box.max - box.min;
    const float across = std::clamp(glm::length(size), 0.5f, 60.0f);
    s.bench.view.target = (box.min + box.max) * 0.5f;
    s.bench.view.distance = across * 1.8f;
    s.bench.view.orthoHeight = across * 1.4f;
}

void hookBench() {
    static bool done = false;
    if (done) return;
    done = true;
    Bench& b = st().bench;
    b.snap = 0.0f;
    b.hooks.beforeDraw = [](Renderer&, Scene& own, Scene*, const Camera& camera) {
        State& s = st();
        usePrefabs(own);
        if (s.build) buildPicked(own);
        if (s.picked != kNoEntity && !own.registry.alive(s.picked)) s.picked = s.root;
        if (s.game.update) s.game.update(own, ImGui::GetIO().DeltaTime, camera);
        // On the texels: the smooth sprites stage has a target of its own, which cannot open inside the bench's.
        own.registry.each<SpriteVisual>([](EntityId, SpriteVisual& v) { v.smooth = false; });
        own.registry.each<ModelVisual>([](EntityId, ModelVisual& v) { v.smooth = false; });
        if (s.frame) frameBuilt(own);
        const std::string& clicked = s.inspector.picked;
        s.bench.shapesEntity = clicked.empty() ? kNoEntity : s.picked;
        s.bench.shapesComponents = clicked.empty() ? std::vector<std::string>{} : std::vector<std::string>{clicked};
    };
}

void pick(const std::string& kind) {
    State& s = st();
    s.kind = kind;
    s.build = s.frame = true;
    clearCatalogueComponent();
}

bool knows(const std::string& kind) {
    const Scene* own = st().scene;
    return own && std::ranges::any_of(own->prefabs.list(), [&](std::string_view k) { return k == kind; }); // one list() call: each builds it again
}

std::vector<PrefabFile> filesOf(const std::string& kind) {
    std::vector<PrefabFile> files = st().game.files ? st().game.files(kind) : std::vector<PrefabFile>{};
    if (files.empty()) files.push_back({"Recipe", "engine/src/scene/primitive_prefabs.cpp", "void addPrimitivePrefabs(", "makes it, its size and colour"});
    return files;
}

// Every source file of a prefab.
std::string prefabTip(const std::string& kind) {
    std::string tip = kind;
    for (const PrefabFile& f : filesOf(kind)) tip += std::format("\n\n{}: {}{}", f.what, f.path, f.note.empty() ? "" : "\n" + f.note);
    return tip + "\n\nRight click to open one in VS Code.";
}

void openSource(const std::string& path, int line) {
    std::string error;
    st().message = openInVsCode(path, line, error) ? "" : error;
}

// Every component on an entity and its children, each once.
void addComponentsOf(const Scene& scene, EntityId e, std::map<std::string, std::string>& byFull) {
    for (const ComponentType& c : componentTypes(scene, e)) byFull.try_emplace(c.full, c.name);
    for (EntityId child : childrenOf(scene, e)) addComponentsOf(scene, child, byFull);
}

// The prefab's right-click menu: its source files, and the code of its components (it stands on the bench: a right click picks it).
void prefabMenu(const std::string& kind) {
    State& s = st();
    if (!ImGui::BeginPopupContextItem()) return;
    if (ImGui::IsWindowAppearing() && kind != s.kind) pick(kind);
    for (const PrefabFile& f : filesOf(kind)) {
        if (ImGui::MenuItem(std::format("Open {}", f.what).c_str(), f.path.substr(f.path.rfind('/') + 1).c_str())) openSource(f.path, lineStartingWith(f.path, f.at));
        tooltip(f.path);
    }
    if (ImGui::BeginMenu("Open component definition")) {
        std::map<std::string, std::string> byFull;
        if (!s.build && s.kind == kind && s.root != kNoEntity && s.scene->registry.alive(s.root)) addComponentsOf(*s.scene, s.root, byFull);
        for (const auto& [full, name] : byFull) {
            std::string file;
            int line = 0;
            const bool found = findComponentDefinition(full, file, line);
            if (ImGui::MenuItem(std::format("{}##{}", name, full).c_str(), file.substr(file.rfind('/') + 1).c_str(), false, found)) openSource(file, line);
            if (found) tooltip(std::format("{}:{}", file, line));
        }
        if (byFull.empty()) ImGui::TextDisabled("Nothing was built");
        ImGui::EndMenu();
    }
    ImGui::EndPopup();
}

void listPanel() {
    State& s = st();
    ImGui::TextUnformatted("Prefabs");
    helpMark("A prefab is a recipe with a name. In Godot it is a .tscn file; here it is a C++ function that makes an entity and adds "
             "its components, then fills in their values from data files.\n\n"
             "An entity is only a number. What it is comes from the components attached to it: give it a Transform and a ModelVisual "
             "and it is a thing you can see; add Health and it can be hurt. This is what ECS means: Entities, their Components, and "
             "Systems (the code that runs over every entity carrying certain components).\n\n"
             "Click a name to run its recipe here. Right click it to open the files it is made from in VS Code.");
    if (!s.scene) return ImGui::TextDisabled("Starting the bench...");
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputTextWithHint("##filter", "filter", &s.filter);
    const PrefabRegistry& prefabs = s.scene->prefabs;
    std::vector<std::string> folders; // in the order they first appear
    std::map<std::string, std::vector<std::string>> byFolder;
    for (const std::string_view k : prefabs.list()) {
        const std::string kind(k), folder(prefabs.groupOf(k));
        if (!s.filter.empty() && ImStristr(kind.c_str(), nullptr, s.filter.c_str(), nullptr) == nullptr) continue;
        if (!byFolder.contains(folder)) folders.push_back(folder);
        byFolder[folder].push_back(kind);
    }
    ImGui::BeginChild("##prefabs", ImVec2(0, 0), ImGuiChildFlags_Borders);
    for (const std::string& folder : folders) {
        if (!ImGui::CollapsingHeader(std::format("{} ({})###{}", folder, byFolder[folder].size(), folder).c_str(), ImGuiTreeNodeFlags_DefaultOpen)) continue;
        for (const std::string& kind : byFolder[folder]) {
            if (ImGui::Selectable(std::format("{}##{}", kind, folder).c_str(), kind == s.kind)) pick(kind);
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) tooltip(prefabTip(kind));
            prefabMenu(kind);
        }
    }
    if (folders.empty()) ImGui::TextDisabled("None match");
    ImGui::EndChild();
}

// The root and its children, one picked: its components show below.
void entityTree(const Scene& scene, EntityId e, int depth) {
    State& s = st();
    const std::optional<SceneTreeNode> node = sceneTreeNode(scene, e);
    if (!node) return;
    ImGui::PushID(static_cast<int>(e));
    if (depth > 0) ImGui::Indent();
    if (ImGui::Selectable(std::format("{}  (entity {})", node->kind, e).c_str(), e == s.picked)) s.picked = e, s.inspector.picked.clear();
    tooltip(depth == 0 ? "The entity the recipe made. Its number is only valid on this bench: the level has its own entities, with their own numbers."
                       : "A child entity: an entity of its own, attached to the one above it, so it moves with it. Click it to see its components.");
    for (EntityId c : childrenOf(scene, e)) entityTree(scene, c, depth + 1);
    if (depth > 0) ImGui::Unindent();
    ImGui::PopID();
}

// What the components' sections say on the bench: their tooltips, and the mark at the right of each row.
void hookInspector() {
    State& s = st();
    if (s.inspector.tip) return;
    s.inspector.tip = componentTip;
    s.inspector.docs = [](const ComponentType& c) {
        if (!ImGui::TreeNodeEx("Every field and its type", markOf(*st().scene, st().picked, c) == Mark::NameOnly ? ImGuiTreeNodeFlags_DefaultOpen : 0)) return;
        componentFieldDocs(c.full);
        ImGui::TreePop();
    };
    s.inspector.mark = [](const ComponentType& c) {
        const State& s = st();
        const Mark mark = markOf(*s.scene, s.picked, c);
        ImGui::SameLine(ImGui::GetContentRegionMax().x - ImGui::CalcTextSize("name only").x);
        ImGui::TextColored(markColour(mark), "%s", markName(mark));
        tooltip(std::string("\n") + markHelp(mark), ImGuiHoveredFlags_AllowWhenOverlappedByItem); // under the row's own
    };
}

// The picked entity's components: the Level tab's inspector, on the bench's scene (bench_inspector.h).
void componentList(Scene& scene, EntityId e) {
    State& s = st();
    ImGui::Text("Components (%d)", static_cast<int>(componentTypes(scene, e).size()));
    helpMark("Every component attached to this entity, asked of the ECS itself, so nothing can be missing.\n\n"
             "It shows this one entity: parts on a child are listed when you pick the child above. And it shows what the recipe "
             "attached: some components only come during play (one is added while a zombie is dying, for example).\n\n"
             "Open one to see its fields. Clicking it also draws its shapes in the view, if it has any (a collider, a hurtbox).\n\n"
             "The word at the right says how much the editor can do with it: hover it to read why.");
    s.inspector.noKeep = e != s.root ? "This is a part: only values on the whole thing can be kept" : s.game.noKeep ? s.game.noKeep(s.kind) : std::string();
    hookInspector();
    studioComponentsUi(scene, e, s.inspector);
}

void componentsPanel() {
    State& s = st();
    if (isCatalogueComponentPicked()) { // from the list of all components
        if (s.root != kNoEntity) {
            if (ImGui::Button(std::format("Back to {}###back", s.kind).c_str())) clearCatalogueComponent();
            tooltip("Shows the components of what stands on the bench again.");
        }
        return catalogueComponentDetails();
    }
    if (!s.message.empty()) ImGui::TextWrapped("%s", s.message.c_str());
    if (!s.scene || s.root == kNoEntity || !s.scene->registry.alive(s.root)) return ImGui::TextDisabled("Pick a prefab at the left");
    if (ImGui::Button("Reset")) s.build = true;
    tooltip("Builds it again from its recipe: this copy, and anything changed on it, goes.");
    ImGui::SeparatorText("Entity");
    entityTree(*s.scene, s.root, 0);
    ImGui::Separator();
    if (s.scene->registry.alive(s.picked)) componentList(*s.scene, s.picked);
}

void viewPanel(Renderer* r) {
    State& s = st();
    ImGui::TextDisabled("%s", s.kind.empty() ? "Nothing on the bench" : s.kind.c_str());
    helpMark("The bench is a small world of its own, apart from the level. What stands here is a separate copy: the running game never "
             "sees it, and no gameplay runs on it (no AI, no damage), so it stands still.");
    s.bench.viewPanel(r, "##entity");
    if (s.root != kNoEntity) editor::keepFramesComing(); // an agent's sprite animates
}

void workspace(ImGuiViewport* vp, Renderer* renderer) {
    static bool checked = false;
    studioDock(vp, "studio_entity2", checked, [](ImGuiID dock) {
        ImGuiID centre = dock;
        ImGuiID left = ImGui::DockBuilderSplitNode(centre, ImGuiDir_Left, 0.2f, nullptr, &centre);
        const ImGuiID below = ImGui::DockBuilderSplitNode(left, ImGuiDir_Down, 0.55f, nullptr, &left);
        const ImGuiID right = ImGui::DockBuilderSplitNode(centre, ImGuiDir_Right, 0.42f, nullptr, &centre);
        ImGui::DockBuilderDockWindow("Entities###en_list", left);
        ImGui::DockBuilderDockWindow("All components###en_catalogue", below);
        ImGui::DockBuilderDockWindow("View###en_view", centre);
        ImGui::DockBuilderDockWindow("Components###en_components", right);
    });
    studioPanel("Entities###en_list", listPanel);
    studioPanel("All components###en_catalogue", componentCatalogueList);
    studioPanel("View###en_view", [renderer] { viewPanel(renderer); }, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    studioPanel("Components###en_components", componentsPanel);
}

void describeEntity(const Scene& scene, EntityId e, int depth, std::string& out) {
    const std::optional<SceneTreeNode> node = sceneTreeNode(scene, e);
    out += std::format("{:{}}{} (entity {})\n", "", depth * 2, node ? node->kind : "?", e);
    for (const ComponentType& c : componentTypes(scene, e)) out += std::format("{:{}}{}: {}\n", "", depth * 2 + 2, c.name, markName(markOf(scene, e, c)));
    for (EntityId c : childrenOf(scene, e)) describeEntity(scene, c, depth + 1, out);
}

std::string describeTab() {
    const State& s = st();
    if (!s.scene) return "the bench has not drawn yet (ed_tab entity)\n";
    std::string out = std::format("{} prefabs; bench entities {}\n", s.scene->prefabs.list().size(), s.scene->registry.entities().size());
    if (!s.message.empty()) out += s.message + "\n";
    if (s.root == kNoEntity || !s.scene->registry.alive(s.root)) return out + "nothing built\n";
    describeEntity(*s.scene, s.root, 0, out);
    return out;
}

} // namespace

void entitytab::tooltip(const std::string& text, ImGuiHoveredFlags also) {
    if (!ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | also) || !ImGui::BeginTooltip()) return;
    ImGui::PushTextWrapPos(ImGui::GetFontSize() * 28.0f);
    ImGui::TextUnformatted(text.c_str());
    ImGui::PopTextWrapPos();
    ImGui::EndTooltip();
}

void entitytab::helpMark(const char* text) {
    ImGui::SameLine();
    ImGui::TextDisabled("(?)");
    tooltip(text);
}

std::string entitytab::componentHelp(const std::string& name) {
    const auto it = helpTexts().find(name);
    return it == helpTexts().end() ? std::string() : it->second;
}

void setBenchPrefabs(BenchPrefabs prefabs) { st().game = std::move(prefabs); }

void setComponentHelp(const std::string& component, std::string text) { helpTexts()[component] = std::move(text); }

void registerEntityTab() {
    addEngineHelp();
    registerComponentCatalogue();
    console().addCommand("ed_entity", "ed_entity [prefab]: the studio's Entity tab: builds a prefab on its bench, then lists its entities and their components "
                                      "(editable, read only, or name only: not reflected)",
                         [](const Console::Args& a, std::string& out) {
                             State& s = st();
                             if (a.size() > 1) {
                                 if (s.scene && !knows(a[1])) return void(out += "no prefab " + a[1] + "\n");
                                 pick(a[1]);
                                 if (s.scene) buildPicked(*s.scene);
                             }
                             out += describeTab();
                         });
    console().addCommand("ed_entity_files", "ed_entity_files <prefab>: the source files its right-click menu opens in the studio's Entity tab, and the line of each (0: not found)",
                         [](const Console::Args& a, std::string& out) {
                             if (a.size() < 2) return void(out += "ed_entity_files <prefab>\n");
                             for (const PrefabFile& f : filesOf(a[1])) out += std::format("{}: {}:{}\n", f.what, f.path, lineStartingWith(f.path, f.at));
                         });
    setStudioWorkspace("Entity", {.workspace = workspace,
                                  .render = [](Renderer& r, Scene* game) {
                                      hookBench();
                                      st().bench.render(r, game);
                                  },
                                  .hint = "Entity: pick a prefab to build it on the bench; " + Bench::hint(),
                                  .describe = describeTab});
}

} // namespace dangine
