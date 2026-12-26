#pragma once
// A flow field: for every tile of a CostMap, the effort to reach the nearest target and the way to
// go next. Built by a Dijkstra search out from the targets, over the moves a mover could make into
// each tile: the link's length, plus climbCost per metre climbed and dropCost per metre dropped, plus
// the weighted modifier fields of the tile entered. A step up higher than climbLimit or down deeper
// than dropLimit is no move at all, so a cliff can be dropped off but not climbed back. A diagonal
// needs both orthogonal moves around it, so paths never cut a wall's or a cliff's corner.
//
//   flowfield::FieldSettings s;                       // climb 0.25 m, drop anything
//   flowfield::Field f = flowfield::computeField(map, {{10, 4}}, s, mods);
//   glm::vec3 heading = f.smoothAt(pos.x, pos.z);     // unit, flat (y 0); zero at a target or unreached
//
// FlowFields runs this on a worker; it is a pure function, so tests call it directly.
#include <dangine/flowfield/cost_map.h>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <atomic>
#include <limits>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace dangine::flowfield {

inline constexpr float kUnreached = std::numeric_limits<float>::infinity();

// A named layer of per-tile values on the map (danger, crowding, a building's footprint...).
// Additive: entering a tile costs weight x value more. Blocking: a value above 0.5 closes the tile.
struct ModField {
    std::string name;
    bool blocking = false;
    int width = 0, height = 0;
    std::vector<float> values; // row-major, width x height

    ModField() = default;
    ModField(std::string name_, int w, int h, bool blocking_ = false);
    void resize(int w, int h); // keeps nothing when the size changes
    bool inside(int x, int z) const { return x >= 0 && z >= 0 && x < width && z < height; }
    float at(int x, int z) const { return inside(x, z) ? values[static_cast<size_t>(z * width + x)] : 0.0f; }
    void set(int x, int z, float v);
    void add(int x, int z, float v);
    void clear();
    void fade(float factor); // every value times factor (a decaying heat map)
};

struct FieldSettings {
    float climbLimit = 0.25f;       // highest step up at a tile edge a mover takes, m (higher: no move)
    float dropLimit = 100.0f;       // deepest step down, m
    float climbCost = 4.0f;         // extra effort per metre climbed
    float dropCost = 4.0f;          // extra effort per metre dropped
    float effortCutoff = kUnreached; // tiles that would cost more stay unreached
    // Modifier field weights by name. A field not listed counts with weight 1; weight <= 0 ignores it.
    std::vector<std::pair<std::string, float>> weights;

    float weightOf(const std::string& name) const;
};

struct Field {
    int width = 0, height = 0;
    float tileSize = 1.0f;
    glm::vec2 origin{0.0f};
    std::vector<float> effort; // per tile; kUnreached where no path leads to a target
    std::vector<int> next;     // per tile: the tile to step into, -1 at a target or unreached
    std::vector<glm::vec2> dir; // per tile: unit (x, z) toward next's centre; zero at a target or unreached
    std::vector<int> targets;   // target tiles
    float highestEffort = 0.0f; // of the reached tiles
    int reached = 0;            // tiles with a path
    bool complete = false;      // false: cancelled before the search finished

    bool inside(int x, int z) const { return x >= 0 && z >= 0 && x < width && z < height; }
    glm::ivec2 tileAt(float worldX, float worldZ) const;
    // The tile's own heading at a world point: unit, flat; zero at a target, unreached or off the map.
    glm::vec3 vectorAt(float worldX, float worldZ) const;
    // The headings of the four nearest tile centres blended by distance (bilinear), normalised:
    // continuous across tile edges. Falls back to vectorAt where the blend cancels out.
    glm::vec3 smoothAt(float worldX, float worldZ) const;
    float effortAt(float worldX, float worldZ) const; // kUnreached off the map
    bool reachable(float worldX, float worldZ) const { return effortAt(worldX, worldZ) < kUnreached; }
};

// Builds the field toward `targets` (tile coordinates; ones off the map or impassable are skipped).
// `mods` are the map's modifier fields (sized as the map, else ignored). `stop`, polled now and then,
// abandons the search (the result has complete == false).
Field computeField(const CostMap& map, std::span<const glm::ivec2> targets, const FieldSettings& settings,
                   std::span<const ModField> mods = {}, const std::atomic<bool>* stop = nullptr);

// The cost of the move from tile `from` into its neighbour in direction d under these settings, without
// modifier fields; kUnreached when the move is not allowed. Diagonals check both orthogonal moves around them.
float moveCost(const CostMap& map, int from, int d, const FieldSettings& settings);

} // namespace dangine::flowfield
