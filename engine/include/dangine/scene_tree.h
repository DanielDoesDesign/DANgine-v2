#pragma once
// The scene as a tree for tools (docs/engine/scene_tree.md): the render layers a frame is drawn in,
// then the entities under their parents. The editor's Scene tree panel reads it; the eyes call
// setSceneLayerShown and setViewHidden. Nothing here changes gameplay or the level file.
//   for (const SceneTreeNode& n : sceneTreeNodes(scene)) ...   // depth first, n.depth indents
//   setSceneLayerShown(scene, "sprites", false);               // hide every sprite
#include <dangine/registry.h>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace dangine {

struct Scene;
struct TypeInfo;

// One layer of the frame: each A and B stage (render/stages.h: "sky", "world", "sprites", "pixel_2d",
// "picture", "smooth_sprites", "hud", and any a game adds; spaces become underscores), then "debug"
// (C, the r_debug_draw cvar) and "editor" (D, its editor overlay stage).
struct SceneTreeLayer {
    std::string id;    // what setSceneLayerShown and scene_layer take
    std::string label; // what a tool shows
    std::string help;  // what it holds, one line
    bool shown = true;
};

std::vector<SceneTreeLayer> sceneLayers(const Scene& scene);
// False for an unknown layer.
bool setSceneLayerShown(Scene& scene, std::string_view id, bool shown);

struct SceneTreeNode {
    EntityId id = kNoEntity;
    std::string kind;       // Name.kind, else what it carries in brackets: "(model)", "(sprite)", ...
    int depth = 0;          // 0 for a root
    int levelIndex = -1;    // LevelRef.index; -1: spawned at run time
    std::string panel;      // UiPanel.name, empty without one
    bool hidden = false;    // the game's Hidden
    bool viewHidden = false; // the tree's eye (ViewHidden)
    bool smooth = false; // drawn on the smooth sprites stage (SpriteVisual::smooth), not in the frame
    int children = 0;
};

// Every entity but the editor's own (ToolOnly), parents before their children.
std::vector<SceneTreeNode> sceneTreeNodes(const Scene& scene);
// One entity's node, without building the tree (an inspector, every frame); none if it is gone or ToolOnly.
std::optional<SceneTreeNode> sceneTreeNode(const Scene& scene, EntityId e);
// One component on an entity: its short name ("Health") and its C++ name ("dangine::combat::Health").
struct ComponentType {
    std::string name;
    std::string full;
};
// Every component an entity carries, the game's too (Registry::componentTypeNames), by name. For inspectors.
std::vector<ComponentType> componentTypes(const Scene& scene, EntityId e);
// How tools show and edit it: its reflection (reflect.h), by its short name or, where two components share
// one (the engine's Interactable and a game's), its full name; null when e's component is not reflected.
const TypeInfo* reflectionOf(const Scene& scene, EntityId e, const ComponentType& component);
// The same, short names only.
std::vector<std::string> componentsOf(const Scene& scene, EntityId e);

// The C++ name of every component type this program's code uses with a registry, on an entity or not
// (registry.h records each by itself): sorted, each once; unnamed namespaces left out of the names.
std::vector<std::string> usedComponentTypes();
// Adds the component of that C++ name ("dangine::combat::Health") to e with its starting values, or takes
// it off; for tools, which have only the name. False: no such type, it cannot be made empty, or e has it
// already (add) or has none (remove). Not SceneNode: attachChild and detachChild keep both its ends.
bool addComponentByName(Scene& scene, EntityId e, const std::string& full);
bool removeComponentByName(Scene& scene, EntityId e, const std::string& full);

// The eye: ViewHidden on or off (its children are hidden with it, as Hidden does).
void setViewHidden(Scene& scene, EntityId e, bool hidden);
// The layers, then the tree, one line each (the scene_tree command).
std::string printSceneTree(const Scene& scene);

} // namespace dangine
