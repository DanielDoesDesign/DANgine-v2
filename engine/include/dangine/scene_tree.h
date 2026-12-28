#pragma once
// The scene as a tree for tools (docs/engine/scene_tree.md): the render layers a frame is drawn in,
// then the entities under their parents. The editor's Scene tree panel reads it; the eyes call
// setSceneLayerShown and setViewHidden. Nothing here changes gameplay or the level file.
//   for (const SceneTreeNode& n : sceneTreeNodes(scene)) ...   // depth first, n.depth indents
//   setSceneLayerShown(scene, "sprites", false);               // hide every sprite
#include <dangine/registry.h>

#include <string>
#include <string_view>
#include <vector>

namespace dangine {

struct Scene;

// One layer of the frame: "sky", "world", "sprites", "frame2d", "screen", "overlay" (the renderer's
// RenderLayer mask) and "debug" (the r_debug_draw cvar).
struct SceneTreeLayer {
    std::string id;    // what setSceneLayerShown and scene_layer take
    std::string label; // what a tool shows
    std::string help;  // what it holds, one line
    bool shown = true;
};

std::vector<SceneTreeLayer> sceneLayers(const Scene& scene);
// False for an unknown layer, or a renderer layer without a renderer.
bool setSceneLayerShown(Scene& scene, std::string_view id, bool shown);

struct SceneTreeNode {
    EntityId id = kNoEntity;
    std::string kind;       // Name.kind, else what it carries in brackets: "(model)", "(sprite)", ...
    int depth = 0;          // 0 for a root
    int levelIndex = -1;    // LevelRef.index; -1: spawned at run time
    std::string panel;      // UiPanel.name, empty without one
    bool hidden = false;    // the game's Hidden
    bool viewHidden = false; // the tree's eye (ViewHidden)
    bool playerLayer = false; // drawn on the player layer (SpriteVisual::playerLayer), not in the frame
    int children = 0;
};

// Every entity but the editor's own (ToolOnly), parents before their children.
std::vector<SceneTreeNode> sceneTreeNodes(const Scene& scene);
// The engine components an entity carries, by name ("Transform", "SpriteVisual", ...), for an inspector.
std::vector<std::string> componentsOf(const Scene& scene, EntityId e);
// The eye: ViewHidden on or off (its children are hidden with it, as Hidden does).
void setViewHidden(Scene& scene, EntityId e, bool hidden);
// The layers, then the tree, one line each (the scene_tree command).
std::string printSceneTree(const Scene& scene);

} // namespace dangine
