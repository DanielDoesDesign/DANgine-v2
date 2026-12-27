// The scene as a tree for tools (scene_tree.h): the frame's layers, then the entities by parent.
#include <dangine/scene_tree.h>

#include <dangine/components.h>
#include <dangine/cvar.h>
#include <dangine/renderer.h>
#include <dangine/scene.h>
#include <dangine/scene_node.h>

#include <array>
#include <format>

namespace dangine {

namespace {

struct LayerDef {
    const char* id;
    const char* label;
    RenderLayer layer; // RenderLayer::Count: the debug layer (r_debug_draw)
};

constexpr std::array<LayerDef, 7> kLayers{{
    {"sky", "Sky", RenderLayer::Sky},
    {"world", "World (3D)", RenderLayer::World},
    {"sprites", "Sprites", RenderLayer::Sprites},
    {"frame2d", "Frame 2D", RenderLayer::Frame2D},
    {"screen", "Screen (HUD, UI)", RenderLayer::Screen2D},
    {"overlay", "Overlay", RenderLayer::Overlay},
    {"debug", "Debug draw", RenderLayer::Count},
}};

// An entity without a Name, by what it carries: "(model)", "(sprite)", ...
std::string unnamedKind(const Registry& reg, EntityId e) {
    if (reg.has<RigVisual>(e)) return "(rig)";
    if (reg.has<ModelVisual>(e)) return "(model)";
    if (reg.has<SpriteVisual>(e)) return "(sprite)";
    if (reg.has<LightSource>(e)) return "(light)";
    if (reg.has<BlobShadow>(e)) return "(shadow)";
    if (reg.has<Solid>(e)) return "(solid)";
    return "(entity)";
}

void addNode(const Scene& scene, EntityId e, int depth, std::vector<SceneTreeNode>& out) {
    const Registry& reg = scene.registry;
    if (reg.has<ToolOnly>(e)) return;
    SceneTreeNode n;
    n.id = e;
    const Name* name = reg.get<Name>(e);
    n.kind = name && !name->kind.empty() ? name->kind : unnamedKind(reg, e);
    n.depth = depth;
    if (const LevelRef* ref = reg.get<LevelRef>(e)) n.levelIndex = ref->index;
    if (const UiPanel* p = reg.get<UiPanel>(e)) n.panel = p->name;
    n.hidden = reg.has<Hidden>(e);
    n.viewHidden = reg.has<ViewHidden>(e);
    const std::vector<EntityId>& kids = childrenOf(scene, e);
    n.children = static_cast<int>(kids.size());
    out.push_back(std::move(n));
    for (EntityId c : kids) addNode(scene, c, depth + 1, out);
}

} // namespace

std::vector<SceneTreeLayer> sceneLayers(const Scene& scene) {
    std::vector<SceneTreeLayer> out;
    for (const LayerDef& d : kLayers) {
        bool shown = true;
        if (d.layer == RenderLayer::Count) {
            const CVar* v = cvars().find("r_debug_draw");
            shown = !v || v->asBool();
        } else if (scene.renderer) {
            shown = scene.renderer->layerShown(d.layer);
        }
        out.push_back({d.id, d.label, shown});
    }
    return out;
}

bool setSceneLayerShown(Scene& scene, std::string_view id, bool shown) {
    for (const LayerDef& d : kLayers) {
        if (id != d.id) continue;
        if (d.layer == RenderLayer::Count) return cvars().set("r_debug_draw", shown ? "1" : "0") == CVarRegistry::SetResult::Ok;
        if (!scene.renderer) return false;
        scene.renderer->setLayerShown(d.layer, shown);
        return true;
    }
    return false;
}

std::vector<SceneTreeNode> sceneTreeNodes(const Scene& scene) {
    std::vector<SceneTreeNode> out;
    for (EntityId r : roots(scene)) addNode(scene, r, 0, out);
    return out;
}

void setViewHidden(Scene& scene, EntityId e, bool hidden) {
    Registry& reg = scene.registry;
    if (!reg.alive(e)) return;
    if (hidden && !reg.has<ViewHidden>(e)) reg.add<ViewHidden>(e);
    if (!hidden && reg.has<ViewHidden>(e)) reg.remove<ViewHidden>(e);
}

std::string printSceneTree(const Scene& scene) {
    std::string out = "layers:";
    for (const SceneTreeLayer& l : sceneLayers(scene)) out += std::format(" {}{}", l.shown ? "" : "-", l.id);
    out += "\n";
    for (const SceneTreeNode& n : sceneTreeNodes(scene)) {
        out += std::format("{:{}}{} {}", "", n.depth * 2, n.id, n.kind);
        out += n.levelIndex >= 0 ? std::format(" [level {}]", n.levelIndex) : std::string(" [spawned]");
        if (!n.panel.empty()) out += std::format(" panel={}", n.panel);
        if (n.hidden) out += " hidden";
        if (n.viewHidden) out += " eye-off";
        out += "\n";
    }
    return out;
}

} // namespace dangine
