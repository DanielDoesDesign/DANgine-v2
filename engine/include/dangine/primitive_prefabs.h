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

namespace dangine {

struct Scene;

void addPrimitivePrefabs(Scene& scene);

} // namespace dangine
