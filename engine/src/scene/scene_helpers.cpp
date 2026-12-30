#include <dangine/scene_helpers.h>

#include <dangine/agent.h>
#include <dangine/ai/brain.h>
#include <dangine/camera/iso_camera.h>
#include <dangine/components.h>
#include <dangine/core_systems.h>
#include <dangine/cvar.h>
#include <dangine/debug_draw.h>
#include <dangine/devtools.h>
#include <dangine/draw.h>
#include <dangine/engine_menu.h>
#include <dangine/settings_dialog.h>
#include <dangine/math.h>
#include <dangine/player.h>
#include <dangine/probe.h>
#include <dangine/scene.h>
#include <dangine/scene_node.h>

#include <glm/trigonometric.hpp>

#include <format>
#include <utility>
#include <vector>

namespace dangine {

namespace {
struct Helper {
    const char* cvar;
    const char* label;
    const char* help;
    const char* fallback = "1";
};
constexpr Helper kHelpers[] = {
    {"dbg_parents", "Parent lines", "screen helper: a line from each child entity to its parent"},
    {"dbg_origins", "Entity crosses", "screen helper: a cross at each entity's position, a tick the way it faces"},
    {"dbg_bounds", "Bounding boxes", "screen helper: boxes round solids, character bodies and sprite quads"},
    {"dbg_names", "Names", "screen helper: each entity's name above it"},
    {"dbg_cameras", "Cameras", "screen helper: camera entities, an iso camera's focus and a line to it"},
    {"dbg_pick", "Pick boxes", "screen helper: the box the editor's picker tests for each entity (the hovered one brighter)", "0"},
    {"dbg_ai", "AI", "screen helper: over each agent, its brain and state as small text, after the game's coloured state squares"},
};
int g_drawn = 0;
int g_hookBoxes = 0; // boxes the bounds hooks gave last frame
std::vector<BoundsHook> g_boundsHooks;
std::vector<AiBadgeHook> g_aiHooks;

// dbg_ai: the agent's badge, above its box.
void drawAiBadge(const Scene& scene, EntityId e, const Transform& shown) {
    const Registry& reg = scene.registry;
    AiBadge badge;
    if (const Brain* b = reg.get<Brain>(e))
        badge.text = !b->decision.empty() ? std::format("{}: {}", b->type, b->decision)
                     : b->state.empty()   ? b->type
                                          : std::format("{}: {} {:.1f}s", b->type, b->state, b->stateTime);
    else if (const Controller* c = reg.get<Controller>(e))
        badge.text = c->kind;
    for (const AiBadgeHook& hook : g_aiHooks) hook(scene, e, badge);
    // Its height from its body or pick box: cheap (not its children's bounds, each frame).
    float height = 1.8f;
    if (const AgentBody* a = reg.get<AgentBody>(e); a && a->body) height = a->body->settings().height;
    else if (const PickBox* p = reg.get<PickBox>(e)) height = p->max.y;
    debug::badge({shown.position.x, shown.position.y + height + 0.15f, shown.position.z}, badge.swatches, badge.text);
}

bool on(const char* cvar) {
    const CVar* v = cvars().find(cvar);
    return v && v->asBool();
}

const glm::vec4 kParent{0.3f, 0.9f, 1.0f, 1.0f};
const glm::vec4 kOrigin{1.0f, 1.0f, 1.0f, 0.8f};
const glm::vec4 kBounds{0.4f, 1.0f, 0.4f, 0.9f};
const glm::vec4 kSolid{1.0f, 0.55f, 0.2f, 0.9f};
const glm::vec4 kCamera{1.0f, 0.3f, 1.0f, 1.0f};
const glm::vec4 kPick{1.0f, 0.9f, 0.2f, 0.45f};
const glm::vec4 kPickHover{1.0f, 1.0f, 0.4f, 1.0f};

// Its box: a solid's own, a character's (width and height at its feet), a sprite's quad.
void drawBounds(const Registry& reg, EntityId e, const Transform& shown) {
    if (const Solid* s = reg.get<Solid>(e)) draw::box(s->box.min, s->box.max, {kSolid});
    const auto character = [&](float halfWidth, float height) {
        draw::box(shown.position - glm::vec3(halfWidth, 0.0f, halfWidth), shown.position + glm::vec3(halfWidth, height, halfWidth), {kBounds});
    };
    if (const Body* b = reg.get<Body>(e)) character(b->settings.halfWidth, b->settings.height);
    else if (const AgentBody* a = reg.get<AgentBody>(e); a && a->body) character(a->body->settings().halfWidth, a->body->settings().height);
    else if (const SpriteVisual* sv = reg.get<SpriteVisual>(e)) {
        const glm::vec3 base = shown.position + glm::vec3(0.0f, sv->lift, 0.0f);
        const float w = sv->size.x * 0.5f;
        draw::box(base - glm::vec3(w, 0.0f, 0.02f), base + glm::vec3(w, sv->size.y, 0.02f), {kBounds});
    }
    for (const BoundsHook& hook : g_boundsHooks) { // a module's bodies
        glm::vec3 mn, mx;
        if (hook(reg, e, shown, mn, mx)) draw::box(mn, mx, {kBounds}), ++g_hookBoxes;
    }
}
} // namespace

void registerSceneHelpers() {
    for (const Helper& h : kHelpers) {
        cvars().add(h.cvar, h.fallback, h.help);
        persistEngineSetting(h.cvar); // kept between runs
    }
    addEngineSettingsPage({"Helpers", [] { // F12 > Settings > Helpers
        for (const Helper& h : kHelpers) settingsToggle(h.cvar, h.label, h.help);
    }});
    watch("dbg_helpers", [] { return g_drawn; }, "screen helpers: entities drawn last frame (dbg_parents, dbg_origins, ...)");
    watch("dbg_hook_bounds", [] { return g_hookBoxes; }, "dbg_bounds: boxes modules gave (addBoundsHook) last frame");
}

void addBoundsHook(BoundsHook hook) { g_boundsHooks.push_back(std::move(hook)); }
void addAiBadgeHook(AiBadgeHook hook) { g_aiHooks.push_back(std::move(hook)); }

void drawSceneHelpers(const Scene& scene) {
    const bool parents = on("dbg_parents"), origins = on("dbg_origins"), bounds = on("dbg_bounds"), names = on("dbg_names"),
               cameras = on("dbg_cameras"), pick = on("dbg_pick"), ai = on("dbg_ai");
    g_drawn = g_hookBoxes = 0;
    if (!parents && !origins && !bounds && !names && !cameras && !pick && !ai) return;
    const Registry& reg = scene.registry;
    Registry& mut = const_cast<Registry&>(reg);
    mut.each<Transform>([&](EntityId e, Transform& t) {
        if (reg.has<ToolOnly>(e)) return;
        const Transform shown = shownTransform(reg, e, t); // as drawn this frame (blended, through its parents)
        const bool camera = reg.has<CameraLens>(e);
        ++g_drawn;
        if (parents)
            if (const EntityId p = parentOf(scene, e); p != kNoEntity)
                if (const Transform* pt = reg.get<Transform>(p)) draw::line(shown.position, shownTransform(reg, p, *pt).position, {kParent});
        if (origins && !camera) {
            draw::cross(shown.position, 0.2f, {kOrigin});
            draw::line(shown.position, shown.position + math::viewDir(glm::radians(shown.yawDeg)) * 0.5f, {kOrigin});
        }
        if (bounds) drawBounds(reg, e, shown);
        if (AABB box; pick && pickBox(const_cast<Scene&>(scene), e, box))
            draw::box(box.min, box.max, {e == scene.highlight ? kPickHover : kPick});
        if (ai && reg.has<Intent>(e) && reg.has<BodyState>(e)) drawAiBadge(scene, e, shown);
        if (names)
            if (const Name* n = reg.get<Name>(e); n && !n->kind.empty() && !camera) debug::text(shown.position + glm::vec3(0.0f, 2.1f, 0.0f), n->kind);
        if (cameras && camera) {
            draw::cross(shown.position, 0.5f, {kCamera});
            if (const auto* iso = dynamic_cast<const IsoCamera*>(cameraAt(scene, e))) {
                const glm::vec3 focus = iso->worldFocus();
                draw::circle(focus, 0.4f, {kCamera});
                draw::line(shown.position, focus, {kCamera});
            }
        }
    });
}

} // namespace dangine
