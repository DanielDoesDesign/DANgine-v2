#pragma once
// The engine's primitive prefabs: "box", "sphere", "cylinder" and "ramp", solid-colour shapes
// (primitives.h, drawn as Draw3D) standing on their position, for blocking out and marking. A game
// adds them with one call, like the lights (light_prefabs.h); they go in the "Primitives" folder and
// the editor's Place panel. A level entry:
//
//   {"type": "box", "pos": [x, z], "yaw": 0, "size": "2 1 2", "colour": "0.8 0.3 0.3"}
//
// size: x y z metres (a sphere's and cylinder's width is x); colour: r g b. A shape of one size is
// uploaded once and shared.
#include <dangine/components.h>

#include <glm/vec3.hpp>

#include <string_view>

namespace dangine {

struct Scene;
class Renderer;

void addPrimitivePrefabs(Scene& scene);

// A primitive's mesh (box, sphere, cylinder or ramp; else a box) at `size`, standing on y 0, uploaded
// once per shape and size; the colour is the caller's.
Draw3D primitiveShape(Renderer& r, std::string_view kind, glm::vec3 size);

} // namespace dangine
