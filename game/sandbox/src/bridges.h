#pragma once
// Bridges: the walkable passages between the overworld and a dungeon (docs/design/STREAMING.md
// stage 4), built in tools/blockbench/scripts/bridges.js. Each drops 3 m through two bends; its
// lowest floor (the dungeon end) is at y = 0.
//
// Anchors, in the model's frame (metres, yaw 0), on the floor:
//   outer  the overworld end, in its opening (which faces +z);
//   swap   inside between the bends, where neither end is in sight (a seamless crossing swaps
//          worlds here);
//   inner  the dungeon end, in its opening (which faces -z), 2 m wide and 3 m tall: one tile.
//
//   prefab          outer              swap                   inner
//   bridge_cave     (-4, 3, 5)         (-1.25, 2.25, 2)       (2, 0, -5)
//   bridge_stairs   (2, 3, 5)          (-0.75, 2.25, 2)       (-4, 0, -5)
#include <glm/vec3.hpp>

#include <string_view>

struct BridgeAnchors {
    std::string_view prefab;
    glm::vec3 outer, swap, inner;
};

inline constexpr BridgeAnchors kBridges[] = {
    {"bridge_cave", {-4.0f, 3.0f, 5.0f}, {-1.25f, 2.25f, 2.0f}, {2.0f, 0.0f, -5.0f}},
    {"bridge_stairs", {2.0f, 3.0f, 5.0f}, {-0.75f, 2.25f, 2.0f}, {-4.0f, 0.0f, -5.0f}},
};

inline const BridgeAnchors* findBridge(std::string_view prefab) {
    for (const BridgeAnchors& b : kBridges) {
        if (b.prefab == prefab) return &b;
    }
    return nullptr;
}
