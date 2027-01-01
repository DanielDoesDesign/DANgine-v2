// The scene as a tree for tools (scene_tree.h): the frame's layers, then the entities by parent.
#include <dangine/scene_tree.h>

#include <dangine/render/stages.h>

#include <dangine/components.h>
#include <dangine/sound.h>
#include <dangine/cvar.h>
#include <dangine/renderer.h>
#include <dangine/scene.h>
#include <dangine/scene_node.h>

#include <algorithm>
#include <array>
#include <span>
#include <string_view>
#include <format>

namespace dangine {

namespace {

// What the built-in stages hold, for the eyes' tooltips; a stage a game adds shows who added it.
const char* stageHelp(std::string_view name) {
    using namespace render::stage;
    if (name == kSky) return "the sky gradient, clouds and sun behind everything";
    if (name == kWorld) return "level meshes, tiles, blocks and models";
    if (name == kSprites) return "billboards and flat sprites: characters, foliage, pickups";
    if (name == kPixel2d) return "2D drawn in the sub-viewport's pixels, under the upscale (pixel-art menus)";
    if (name == kPicture) return "the main sub-viewport, upscaled and placed: hidden, the viewport is black under its other stages";
    if (name == kSmoothSprites) return "agents on the smooth sprites stage: their own pass at window resolution, smooth while moving, on the texels at rest";
    if (name == kHud) return "the HUD and the game's UI panels, after the upscale";
    return nullptr;
}

// A stage's eye id: its name, spaces as underscores (one word for scene_layer).
std::string layerId(std::string_view name) {
    std::string id(name);
    std::replace(id.begin(), id.end(), ' ', '_');
    return id;
}

constexpr const char* kDebugLayer = "debug";   // C: r_debug_draw
constexpr const char* kEditorLayer = "editor"; // D: its editor overlay stage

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

SceneTreeNode makeNode(const Scene& scene, EntityId e, int depth) {
    const Registry& reg = scene.registry;
    SceneTreeNode n;
    n.id = e;
    const Name* name = reg.get<Name>(e);
    n.kind = name && !name->kind.empty() ? name->kind : unnamedKind(reg, e);
    n.depth = depth;
    if (const LevelRef* ref = reg.get<LevelRef>(e)) n.levelIndex = ref->index;
    if (const UiPanel* p = reg.get<UiPanel>(e)) n.panel = p->name;
    n.hidden = reg.has<Hidden>(e);
    n.viewHidden = reg.has<ViewHidden>(e);
    if (const SpriteVisual* s = reg.get<SpriteVisual>(e)) n.smooth = s->smooth;
    n.children = static_cast<int>(childrenOf(scene, e).size());
    return n;
}

void addNode(const Scene& scene, EntityId e, int depth, std::vector<SceneTreeNode>& out) {
    if (scene.registry.has<ToolOnly>(e)) return;
    out.push_back(makeNode(scene, e, depth));
    for (EntityId c : childrenOf(scene, e)) addNode(scene, c, depth + 1, out);
}

} // namespace

std::vector<SceneTreeLayer> sceneLayers(const Scene&) {
    std::vector<SceneTreeLayer> out;
    for (const render::Stage& st : render::stages()) { // A and B, each stage, the game's own included
        if (st.group != render::Group::SubViewport && st.group != render::Group::Viewport) continue;
        const char* help = stageHelp(st.name);
        out.push_back({layerId(st.name), std::format("{} {}", render::groupLetter(st.group), st.name),
                       help ? std::string(help) : std::format("added by {}", st.owner), render::stageShown(st.id)});
    }
    const CVar* debug = cvars().find("r_debug_draw");
    out.push_back({kDebugLayer, "C debug", "debug lines, boxes, labels, the frame rate and the screen helpers (r_debug_draw)", !debug || debug->asBool()});
    out.push_back({kEditorLayer, "D editor", "the editor overlay: gizmos, wireframes, chunk, area and tile outlines",
                   render::stageShown(render::findStage(render::stage::kEditorOverlay))});
    return out;
}

bool setSceneLayerShown(Scene&, std::string_view id, bool shown) {
    if (id == kDebugLayer) return cvars().set("r_debug_draw", shown ? "1" : "0") == CVarRegistry::SetResult::Ok;
    if (id == kEditorLayer) return render::setStageShown(render::findStage(render::stage::kEditorOverlay), shown);
    for (const render::Stage& st : render::stages())
        if ((st.group == render::Group::SubViewport || st.group == render::Group::Viewport) && layerId(st.name) == id)
            return render::setStageShown(st.id, shown);
    return false;
}

std::vector<SceneTreeNode> sceneTreeNodes(const Scene& scene) {
    std::vector<SceneTreeNode> out;
    for (EntityId r : roots(scene)) addNode(scene, r, 0, out);
    return out;
}

std::optional<SceneTreeNode> sceneTreeNode(const Scene& scene, EntityId e) {
    if (!scene.registry.alive(e) || scene.registry.has<ToolOnly>(e)) return std::nullopt;
    int depth = 0;
    for (EntityId p = parentOf(scene, e); p != kNoEntity; p = parentOf(scene, p)) ++depth;
    return makeNode(scene, e, depth);
}

namespace {
// "struct dangine::combat::Health" -> "dangine::combat::Health"; an unnamed namespace is left out.
std::string fullName(std::string_view raw) {
    for (std::string_view prefix : {"struct ", "class ", "enum ", "union "})
        if (raw.starts_with(prefix)) raw.remove_prefix(prefix.size());
    std::string full(raw);
    constexpr std::string_view kUnnamed = "`anonymous namespace'::";
    for (std::size_t at; (at = full.find(kUnnamed)) != std::string::npos;) full.erase(at, kUnnamed.size());
    return full;
}
// "dangine::combat::Health" -> "Health" (the last name outside template brackets)
std::string shortName(const std::string& full) {
    int depth = 0;
    std::size_t cut = 0;
    for (std::size_t i = 0; i + 1 < full.size(); ++i) {
        if (full[i] == '<') ++depth;
        else if (full[i] == '>') --depth;
        else if (depth == 0 && full[i] == ':' && full[i + 1] == ':') cut = i + 2;
    }
    return full.substr(cut);
}

constexpr AgentSlot kAgentSlots[] = {
    {"Intent", "Intent", "what it wants this tick: move, aim, run, jump, actions. Written by the controller or brain, read by the rest"},
    {"Controller", "Controller", "who writes the intent: a registered controller (the keys) or \"brain\""},
    {"Movement", "Movement", "the rules that shape the intent (run, dodge, jetpack...); empty: none"},
    {"AgentBody", "Body (character)", "the engine's character body (Jolt): the player and full agents"},
    {"ProbedBody", "Body (probed)", "a cheap body without a physics shape, moved by the occupancy module: mobs in numbers"},
    {"BodyState", "Body state", "how the body moved last tick, whichever body it is"},
    {"Brain", "Brain", "the AI: a registered brain type writes the intent (only with the controller \"brain\")"},
    {"Visual", "Visual", "what it looks like: an id the game resolves to its sprites"},
};
} // namespace

std::span<const AgentSlot> agentSlots() { return kAgentSlots; }

std::vector<ComponentType> componentTypes(const Scene& scene, EntityId e) {
    std::vector<ComponentType> out;
    for (const char* raw : scene.registry.componentTypeNames(e)) {
        std::string full = fullName(raw);
        std::string name = shortName(full);
        out.push_back({std::move(name), std::move(full)});
    }
    // The agent's slots first, in their order; then the rest by name.
    const auto rank = [](const ComponentType& c) {
        for (std::size_t i = 0; i < std::size(kAgentSlots); ++i)
            if (c.name == kAgentSlots[i].component) return static_cast<int>(i);
        return static_cast<int>(std::size(kAgentSlots));
    };
    std::ranges::sort(out, [&](const ComponentType& a, const ComponentType& b) {
        const int ra = rank(a), rb = rank(b);
        return ra != rb ? ra < rb : a.name < b.name;
    });
    return out;
}

std::vector<std::string> usedComponentTypes() {
    std::vector<std::string> out;
    for (const char* raw : detail::recordedComponentTypes()) out.push_back(fullName(raw));
    std::ranges::sort(out);
    const auto repeats = std::ranges::unique(out);
    out.erase(repeats.begin(), repeats.end());
    return out;
}

std::vector<std::string> componentsOf(const Scene& scene, EntityId e) {
    std::vector<std::string> out;
    for (ComponentType& c : componentTypes(scene, e)) out.push_back(std::move(c.name));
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
        if (n.smooth) out += " layer=smooth";
        out += "\n";
    }
    return out;
}

} // namespace dangine
