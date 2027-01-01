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
#include <dangine/prefab_files.h>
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
    PrefabCopy made;            // what the root was like when built: Save writes what differs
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
        {"Intent", "What it wants to do this tick: move, aim, jump, shoot. Keys or a brain write it, the movement rules adjust it, the body moves by it."},
        {"Controller", "Who writes its intent, by name: the player's keys, or \"brain\", which runs its Brain. The name is looked up among the functions the code has registered (registerController)."},
        {"Movement", "Which movement rules adjust its intent (run, dodge, jetpack), by name, looked up among those registered (registerMovementRules)."},
        {"AgentBody", "Its physics body: what it walks on and bumps into. Like a CharacterBody3D in Godot."},
        {"ProbedBody", "A cheap body for mobs in numbers: it feels for walls and ground without a physics shape."},
        {"BodyState", "How its body moved last tick: speed, on the ground or not."},
        {"Brain", "Its AI: which brain it runs, by name (looked up among those registered, registerBrain), and what that decided. It runs only when its Controller is \"brain\"."},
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
    s.inspector.picked.clear(), s.inspector.before.clear(), s.inspector.added.clear(), s.inspector.removing.clear();
    s.root = own.prefabs.create(s.kind, glm::vec3(0.0f));
    s.picked = s.root;
    s.inspector.filesButton = s.inspector.addRemove = true;
    s.inspector.saves = !prefabFilePath(s.kind).empty();
    s.message = s.root == kNoEntity ? "Nothing was built for " + s.kind : "";
    if (s.root == kNoEntity) return;
    applyTweaks(own, s.root); // as a level does after its recipe (levels.cpp)
    if (Transform* t = own.registry.get<Transform>(s.root)) t->position = glm::vec3(0.0f); // a tweaked position is a level's place, not the bench's
    if (PrevPose* p = own.registry.get<PrevPose>(s.root)) p->position = glm::vec3(0.0f);
    s.made = rememberPrefab(own, s.root);
}

// The copy's changes into its prefab's file, then the copy made again from it.
bool saveBuilt() {
    State& s = st();
    if (!s.scene || s.root == kNoEntity || !s.scene->registry.alive(s.root)) return s.message = "Nothing on the bench", false;
    std::string message;
    const bool ok = savePrefabFile(*s.scene, s.root, s.kind, s.made, message);
    if (ok) buildPicked(*s.scene);
    s.message = message;
    return ok;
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
    tooltip(s.inspector.saves ? "Builds it again from its file: this copy, and anything changed on it since the last Save, goes."
                              : "Builds it again from its recipe: this copy, and anything changed on it, goes.");
    ImGui::SameLine();
    ImGui::BeginDisabled(!s.inspector.saves);
    const bool save = ImGui::Button("Save");
    ImGui::EndDisabled();
    tooltip(s.inspector.saves ? std::format("Writes what you changed on {} (values, components added or removed) into assets/{}. The game uses it for every one it makes "
                                            "from now on; those already in an open level change when it loads again.\n\nChanges to its child entities are not saved: "
                                            "its file holds only the prefab itself.", s.kind, prefabFilePath(s.kind))
                              : s.kind + " has no prefab file: it is made by a recipe in the code, so there is nothing to save into.",
            ImGuiHoveredFlags_AllowWhenDisabled);
    benchComponentsUi(*s.scene, s.root, s.picked, s.inspector, s.kind);
    if (save) saveBuilt(); // after the components: it makes the entity again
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

std::string describeTab() {
    const State& s = st();
    if (!s.scene) return "the bench has not drawn yet (ed_tab entity)\n";
    std::string out = std::format("{} prefabs; bench entities {}\n", s.scene->prefabs.list().size(), s.scene->registry.entities().size());
    if (!s.message.empty()) out += s.message + "\n";
    if (s.root == kNoEntity || !s.scene->registry.alive(s.root)) return out + "nothing built\n";
    return out + describeComponents(*s.scene, s.root);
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

std::string entitytab::whyNotKept(const std::string& kind) { return st().game.noKeep ? st().game.noKeep(kind) : std::string(); }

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
    console().addCommand("ed_entity_component", "ed_entity_component <add|remove> <full name>: adds a component with its starting values to the entity picked on the studio's "
                                                "Entity tab bench, or takes it off (that copy only); no name: lists every one there is",
                         [](const Console::Args& a, std::string& out) {
                             State& s = st();
                             if (a.size() < 3) {
                                 for (const std::string& full : usedComponentTypes()) out += full + "\n";
                                 return;
                             }
                             if (!s.scene || !s.scene->registry.alive(s.picked)) return void(out += "nothing on the bench\n");
                             const bool ok = a[1] == "add" ? addComponentByName(*s.scene, s.picked, a[2]) : a[1] == "remove" && removeComponentByName(*s.scene, s.picked, a[2]);
                             out += ok ? "done\n" : "not done: no such component, or it is there already (add) or not there (remove)\n";
                         });
    console().addCommand("ed_entity_set", "ed_entity_set <Component.field> <value>: changes a field of the entity picked on the studio's Entity tab bench (value as JSON, or text)",
                         [](const Console::Args& a, std::string& out) {
                             State& s = st();
                             const std::size_t dot = a.size() > 2 ? a[1].rfind('.') : std::string::npos;
                             if (dot == std::string::npos || !s.scene || !s.scene->registry.alive(s.picked)) return void(out += "ed_entity_set <Component.field> <value>, with a prefab on the bench\n");
                             const TypeInfo* t = findType(a[1].substr(0, dot));
                             const FieldInfo* f = t && t->component && t->has(s.scene->registry, s.picked) ? t->field(a[1].substr(dot + 1)) : nullptr;
                             nlohmann::json value = nlohmann::json::parse(a[2], nullptr, false);
                             if (value.is_discarded()) value = a[2];
                             out += f && fieldFromJson(*f, t->get(s.scene->registry, s.picked), value) ? "done\n" : "not done: no such field on it, or not its kind of value\n";
                         });
    console().addCommand("ed_entity_save", "ed_entity_save: saves the changes made on the studio's Entity tab bench into the prefab's file (its Save button)",
                         [](const Console::Args&, std::string& out) {
                             saveBuilt();
                             out += st().message + "\n";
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
