#include <dangine/scene_helpers.h>

#include <dangine/agent.h>
#include <dangine/camera/iso_camera.h>
#include <dangine/components.h>
#include <dangine/core_systems.h>
#include <dangine/cvar.h>
#include <dangine/debug_draw.h>
#include <dangine/devtools.h>
#include <dangine/draw.h>
#include <dangine/engine_menu.h>
#include <dangine/math.h>
#include <dangine/player.h>
#include <dangine/scene.h>
#include <dangine/scene_node.h>

#include <glm/trigonometric.hpp>

#include <utility>
#include <vector>

namespace dangine {

namespace {
struct Helper {
    const char* cvar;
    const char* label;
    const char* help;
};
constexpr Helper kHelpers[] = {
    {"dbg_parents", "Parent lines", "screen helper: a line from each child entity to its parent"},
    {"dbg_origins", "Entity crosses", "screen helper: a cross at each entity's position, a tick the way it faces"},
    {"dbg_bounds", "Bounding boxes", "screen helper: boxes round solids, character bodies and sprite quads"},
    {"dbg_names", "Names", "screen helper: each entity's name above it"},
    {"dbg_cameras", "Cameras", "screen helper: camera entities, an iso camera's focus and a line to it"},
};
int g_drawn = 0;
int g_hookBoxes = 0; // boxes the bounds hooks gave last frame
std::vector<BoundsHook> g_boundsHooks;

bool on(const char* cvar) {
    const CVar* v = cvars().find(cvar);
    return v && v->asBool();
}

const glm::vec4 kParent{0.3f, 0.9f, 1.0f, 1.0f};
const glm::vec4 kOrigin{1.0f, 1.0f, 1.0f, 0.8f};
const glm::vec4 kBounds{0.4f, 1.0f, 0.4f, 0.9f};
const glm::vec4 kSolid{1.0f, 0.55f, 0.2f, 0.9f};
const glm::vec4 kCamera{1.0f, 0.3f, 1.0f, 1.0f};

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
        cvars().add(h.cvar, "1", h.help);
        const char* cvar = h.cvar;
        addEngineMenuItem({.menu = "Helpers",
                           .label = h.label,
                           .run = [cvar] { cvars().set(cvar, on(cvar) ? "0" : "1"); },
                           .checked = [cvar] { return on(cvar); }});
    }
    watch("dbg_helpers", [] { return g_drawn; }, "screen helpers: entities drawn last frame (dbg_parents, dbg_origins, ...)");
    watch("dbg_hook_bounds", [] { return g_hookBoxes; }, "dbg_bounds: boxes modules gave (addBoundsHook) last frame");
}

void addBoundsHook(BoundsHook hook) { g_boundsHooks.push_back(std::move(hook)); }

void drawSceneHelpers(const Scene& scene) {
    const bool parents = on("dbg_parents"), origins = on("dbg_origins"), bounds = on("dbg_bounds"), names = on("dbg_names"),
               cameras = on("dbg_cameras");
    g_drawn = g_hookBoxes = 0;
    if (!parents && !origins && !bounds && !names && !cameras) return;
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
