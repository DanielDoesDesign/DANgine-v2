// Component shapes (component_shapes.h): the registry, and the engine's own components' shapes.
#include <dangine/component_shapes.h>

#include <dangine/agent.h>
#include <dangine/components.h>
#include <dangine/player.h>

#include <utility>

namespace dangine {

namespace {

struct Entry {
    std::string name;
    ShapeReader read;
};
std::vector<Entry>& entries() {
    static std::vector<Entry> list;
    return list;
}

const glm::vec4 kCollider{0.4f, 1.0f, 0.4f, 1.0f}; // dbg_bounds' green
const glm::vec4 kPick{1.0f, 0.9f, 0.2f, 1.0f};     // dbg_pick's yellow
const glm::vec4 kSprite{0.45f, 0.75f, 1.0f, 1.0f};

// A character's box: halfWidth either way, height up, at its feet.
ComponentShape characterBox(float halfWidth, float height) {
    return ComponentShape::box({-halfWidth, 0.0f, -halfWidth}, {halfWidth, height, halfWidth}, kCollider);
}

} // namespace

void registerComponentShape(const std::string& name, ShapeReader read) {
    for (Entry& en : entries())
        if (en.name == name) { // registered again (a module's init run twice): the latest wins
            en.read = std::move(read);
            return;
        }
    entries().push_back({name, std::move(read)});
}

std::vector<ShapesOf> componentShapesOf(const Registry& reg, EntityId e) {
    registerEngineComponentShapes();
    std::vector<ShapesOf> out;
    if (!reg.alive(e)) return out;
    for (const Entry& en : entries()) {
        ShapesOf c{en.name, {}};
        en.read(reg, e, c.shapes);
        if (!c.shapes.empty()) out.push_back(std::move(c));
    }
    return out;
}

void registerEngineComponentShapes() {
    static bool done = false;
    if (done) return;
    done = true;
    registerComponentShape<AgentBody>("AgentBody", [](const AgentBody& a, const Registry&, EntityId, ShapeList& out) {
        if (a.body) out.push_back(characterBox(a.body->settings().halfWidth, a.body->settings().height));
    });
    registerComponentShape<Body>("Body", [](const Body& b, const Registry&, EntityId, ShapeList& out) {
        out.push_back(characterBox(b.settings.halfWidth, b.settings.height));
    });
    registerComponentShape<PickBox>("PickBox", [](const PickBox& p, const Registry&, EntityId, ShapeList& out) {
        out.push_back(ComponentShape::box(p.min, p.max, kPick));
    });
    // The quad it is drawn on (camera-facing: shown square to the entity, a sliver deep).
    registerComponentShape<SpriteVisual>("SpriteVisual", [](const SpriteVisual& sv, const Registry&, EntityId, ShapeList& out) {
        const float w = sv.size.x * 0.5f;
        out.push_back(ComponentShape::box({-w, sv.lift, -0.02f}, {w, sv.lift + sv.size.y, 0.02f}, kSprite));
    });
}

} // namespace dangine
