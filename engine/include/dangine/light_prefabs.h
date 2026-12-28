#pragma once
// The engine's light prefabs (docs/engine/environment.md "Lights"): "point_light" and "spot_light",
// entities with a LightSource (components.h) that shade lit meshes (the tile levels') each frame. A game
// adds them to its prefab registry with one call, after its own prefabs; they go in the "Lights" folder
// of the scene tree. A level entry:
//
//   {"type": "point_light", "pos": [x, y, z], "color": [r, g, b], "radius": 8, "intensity": 1.5, "height": 1.5}
//   {"type": "spot_light", "pos": [x, y, z], "yaw": 90, "pitch": 60, "cone": 25, "softness": 0.4, ...}
//   "night": true on either: it comes on as the day/night cycle's daylight goes.
//
// In the editor each light shows as a small star (a ring for its reach, a line for a spot's aim).

namespace dangine {

struct Scene;

void addLightPrefabs(Scene& scene);
// The editor's marks for the lights (debug lines): called while editing.
void drawLightMarks(Scene& scene);

} // namespace dangine
