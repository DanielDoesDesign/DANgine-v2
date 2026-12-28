// The scene as a tree for tools (scene_tree.h): the frame's layers, then the entities by parent.
#include <dangine/scene_tree.h>

#include <dangine/components.h>
#include <dangine/sound.h>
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
    const char* help;
};

constexpr std::array<LayerDef, 8> kLayers{{
    {"sky", "Sky", RenderLayer::Sky, "the sky gradient, clouds and sun behind everything"},
    {"world", "World (3D)", RenderLayer::World, "level meshes, tiles, blocks and models"},
    {"sprites", "Sprites", RenderLayer::Sprites, "billboards and flat sprites: characters, foliage, pickups"},
    {"frame2d", "Frame 2D", RenderLayer::Frame2D, "2D drawn on the low-res frame, under the upscale"},
    {"screen", "Screen (HUD, UI)", RenderLayer::Screen2D, "the HUD and the game's UI panels, after the upscale"},
    {"overlay", "Overlay", RenderLayer::Overlay, "full-res meshes over the picture: gizmos"},
    {"actors", "Actor layer", RenderLayer::Actors, "agents on the actor layer: their own pass at window resolution, smooth while moving, on the texels at rest"},
    {"debug", "Debug draw", RenderLayer::Count, "debug lines, boxes, labels and the screen helpers (r_debug_draw)"},
}};

// An entity without a Name, by what it carries: "(model)", "(sprite)", ...
std::string unnamedKind(const Registry& reg, EntityId e) {
    if (reg.has<RigVisual>(e)) return "(rig)";
    if (reg.has<ModelVisual>(e)) return "(model)";
    if (reg.has<SpriteVisual>(e)) return "(sprite)";
    if (reg.has<LightSource>(e)) return "(light)";
    if (reg.has<BlobShadow>(e)) return "(shadow)";
    if (reg.has<Solid>(e)) return "(solid)";
    if (reg.has<AudioListener>(e)) return "(listener)";
    if (reg.has<MusicPlayer>(e)) return "(music)";
    if (reg.has<SoundEmitter>(e)) return "(sound)";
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
    if (const SpriteVisual* s = reg.get<SpriteVisual>(e)) n.actorLayer = s->actorLayer;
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
        out.push_back({d.id, d.label, d.help, shown});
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

std::vector<std::string> componentsOf(const Scene& scene, EntityId e) {
    const Registry& reg = scene.registry;
    std::vector<std::string> out;
    const auto has = [&]<class T>(const char* name) { if (reg.has<T>(e)) out.emplace_back(name); };
    has.operator()<Name>("Name");
    has.operator()<LevelRef>("LevelRef");
    has.operator()<Transform>("Transform");
    has.operator()<SceneNode>("SceneNode");
    has.operator()<SpriteVisual>("SpriteVisual");
    has.operator()<ModelVisual>("ModelVisual");
    has.operator()<RigVisual>("RigVisual");
    has.operator()<Animator>("Animator");
    has.operator()<BlobShadow>("BlobShadow");
    has.operator()<LightSource>("LightSource");
    has.operator()<LitTint>("LitTint");
    has.operator()<Tint>("Tint");
    has.operator()<Flash>("Flash");
    has.operator()<Solid>("Solid");
    has.operator()<Body>("Body");
    has.operator()<Interactable>("Interactable");
    has.operator()<AudioListener>("AudioListener");
    has.operator()<SoundEmitter>("SoundEmitter");
    has.operator()<MusicPlayer>("MusicPlayer");
    has.operator()<Portal>("Portal");
    has.operator()<Sealed>("Sealed");
    has.operator()<Squash>("Squash");
    has.operator()<Npc>("Npc");
    has.operator()<PlayerStart>("PlayerStart");
    has.operator()<InArea>("InArea");
    has.operator()<PrevPose>("PrevPose");
    has.operator()<Asleep>("Asleep");
    has.operator()<Hidden>("Hidden");
    has.operator()<ViewHidden>("ViewHidden");
    has.operator()<UiPanel>("UiPanel");
    has.operator()<ToolOnly>("ToolOnly");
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
        if (n.actorLayer) out += " layer=actors";
        out += "\n";
    }
    return out;
}

} // namespace dangine
