#pragma once
// Seeded dungeon layouts for grid maps: non-overlapping rectangular rooms joined by L-shaped
// corridors (a spanning chain plus a few loops), so every floor tile is reachable. The engine
// only lays out tiles; what lives in each room is the game's business.
#include <glm/vec2.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace dangine {

struct DungeonGenSettings {
    int width = 40;  // tiles, including the outer wall
    int height = 30;
    int rooms = 8;   // attempted; fewer if they do not fit
    int minRoom = 3; // interior size range, tiles
    int maxRoom = 7;
    int loops = 2;   // extra corridors between non-neighbouring rooms
    std::uint32_t seed = 1;
};

struct DungeonRoom {
    glm::ivec2 min{0}; // first interior tile
    glm::ivec2 size{0};
    glm::ivec2 centre() const { return min + size / 2; }
    bool contains(glm::ivec2 t) const {
        return t.x >= min.x && t.y >= min.y && t.x < min.x + size.x && t.y < min.y + size.y;
    }
};

struct DungeonLayout {
    std::vector<std::string> rows; // '#' wall, '.' floor (GridMap tiles; no 'S')
    std::vector<DungeonRoom> rooms;
    int startRoom = 0; // where the player enters
    int endRoom = 0;   // the room furthest (by walking) from the start
};

DungeonLayout generateDungeon(const DungeonGenSettings& settings);

} // namespace dangine
