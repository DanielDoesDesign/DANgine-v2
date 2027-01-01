#pragma once
// Component shapes (docs/design/AGENTS_TAB.md step 2): what a component takes up, as outlines in its
// entity's space (its Transform's position and yaw; colliders stay upright, so no tilt or scale). A
// component registers once how to read its shapes; a view (the studio's bench) asks for the shapes of
// every component on an entity and draws them, a tick per component to show or hide it.
//
//   registerComponentShape<PickBox>("PickBox", [](const PickBox& p, const Registry&, EntityId, ShapeList& out) {
//       out.push_back(ComponentShape::box(p.min, p.max, {1, 0.9f, 0.2f, 1}));
//   });
//   for (const ShapesOf& c : componentShapesOf(reg, e)) ... // c.name, c.shapes
//
// The engine registers its own (registerEngineComponentShapes, done on the first ask): the body's
// collider (AgentBody, Body), PickBox and the sprite's extent (SpriteVisual). Modules and the game
// register theirs at start.
#include <dangine/registry.h>

#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <functional>
#include <string>
#include <vector>

namespace dangine {

struct ComponentShape {
    enum class Kind {
        Box,      // a..b, its corners
        Cylinder, // a: the middle of its base; radius, height (upright)
        Ring,     // a: its middle; radius (flat on the ground: a reach, a radius)
        Point,    // a: a small cross (a mount, a hand)
    };
    Kind kind = Kind::Box;
    glm::vec3 a{0.0f}, b{0.0f};
    float radius = 0.0f, height = 0.0f;
    glm::vec4 colour{1.0f};

    static ComponentShape box(glm::vec3 lo, glm::vec3 hi, glm::vec4 colour) { return {Kind::Box, lo, hi, 0.0f, 0.0f, colour}; }
    static ComponentShape cylinder(glm::vec3 base, float radius, float height, glm::vec4 colour) {
        return {Kind::Cylinder, base, base, radius, height, colour};
    }
    static ComponentShape ring(glm::vec3 centre, float radius, glm::vec4 colour) { return {Kind::Ring, centre, centre, radius, 0.0f, colour}; }
    static ComponentShape point(glm::vec3 at, glm::vec4 colour) { return {Kind::Point, at, at, 0.0f, 0.0f, colour}; }
};
using ShapeList = std::vector<ComponentShape>;

// Adds the shapes of the component `name` on `e` to `out`; adds nothing when `e` has none.
using ShapeReader = std::function<void(const Registry& reg, EntityId e, ShapeList& out)>;
void registerComponentShape(const std::string& name, ShapeReader read);

template <class T>
void registerComponentShape(const std::string& name, std::function<void(const T&, const Registry&, EntityId, ShapeList&)> read) {
    registerComponentShape(name, [read = std::move(read)](const Registry& reg, EntityId e, ShapeList& out) {
        if (const T* c = reg.get<T>(e)) read(*c, reg, e, out);
    });
}

// The shapes of each registered component on `e` that has any, in registration order.
struct ShapesOf {
    std::string name;
    ShapeList shapes;
};
std::vector<ShapesOf> componentShapesOf(const Registry& reg, EntityId e);

void registerEngineComponentShapes(); // the engine's (once; componentShapesOf calls it)

} // namespace dangine
