#pragma once
// dangine_occupancy (docs/engine/occupancy.md): many movers without a physics body each, never
// stacked on one spot. The grid (grid.h) and the probed body (probed_body.h) joined to a Scene.
//
// A game owns one Occupancy, calls registerOccupancy(scene, occ) in its init, runs
// probedBodySystem(scene, occ, dt) in its tick and drawOccupancy(occ) in its render (the occ_draw
// view). An entity with a ProbedBody and a Transform moves; one with an Occupant as well holds a
// cell: it takes the cell it stands in (or the nearest free one) on its first tick, and does not step
// into a cell another holds (Squadfare's hard block: the move is cancelled).
//
// Watches: occ_count (cells held), occ_cells (cells in the grid), occ_bodies (probed bodies),
// occ_stepped (bodies moved last tick: not asleep), occ_moving (those with speed across the ground
// after it), occ_unplaced (occupants with no cell),
// occ_ms (probedBodySystem's time last tick). Cvar occ_draw 1 outlines the held cells. Command
// occ_at x z: who holds the cell there, and the nearest free cell.
#include <dangine/occupancy/grid.h>
#include <dangine/occupancy/probed_body.h>
#include <dangine/scene.h>

namespace dangine {

// Holds a cell of the grid (placed), or wants one (its first tick, or after a level reset).
struct Occupant {
    glm::ivec2 cell = kNoCell;
    bool placed = false;
};

struct Occupancy {
    OccupancyGrid grid;
    ProbedGround ground; // its bounds are the grid's (reset sets both)
    // The level's own height and wall test (a tile level's height query), used instead of
    // levelGround's on each load; empty: levelGround's.
    std::function<float(float x, float z)> heightHook;
    std::function<bool(const glm::vec3& from, const glm::vec3& to)> blockedHook;
    // The level's own bounds on x / z (a tile level's map), set over levelGround's; empty: levelGround's.
    std::function<void(glm::vec2& min, glm::vec2& max)> boundsHook;
    // Last tick, for the watches.
    int stepped = 0;
    int moving = 0; // stepped with some speed across the ground after the move
    int unplaced = 0;
    double ms = 0.0;

    // The grid and the ground's bounds over [min, max] (x / z); every cell freed.
    void reset(glm::vec2 min, glm::vec2 max, float cellSize = kOccCellSize);
};

// The ground of a loaded level: grid levels their tile rectangle, floor height and open tiles
// (a closed tile is a wall); outdoor levels the terrain's rectangle and height. Tile levels whose
// geometry is not in the GridMap give their own height function instead.
ProbedGround levelGround(const World& world);

// Hooks into the scene: on each level load the grid is cleared and occ.ground set to levelGround
// (with heightHook / blockedHook in place of its own when set); probed bodies count as sleepers
// (sleep.h); the cvar, the command and the watches. `occ` must outlive the scene's use of it.
void registerOccupancy(Scene& scene, Occupancy& occ);
// ProbedBody's shape (component_shapes.h: its cylinder), for a view that shows one with no level
// running (the studio's bench); registerOccupancy does it too. Once.
void registerOccupancyShapes();
// What a level load does: occ.ground from levelGround and the hooks, the grid reset over its bounds.
void resetOccupancy(const Scene& scene, Occupancy& occ);

// Places an Occupant now: claims the cell it stands in, else the nearest free cell, and moves the
// entity to that cell's centre on the ground. False when the grid is full (it stays unplaced).
bool placeOccupant(Scene& scene, Occupancy& occ, EntityId e);
// Frees the entity's cell (call before destroying an occupant; the system also sweeps up after
// destroyed ones).
void releaseOccupant(Scene& scene, Occupancy& occ, EntityId e);

// One tick: every awake ProbedBody moves (probedMove), occupants keep to free cells. Bodies with a
// PrevPose get it set first, for drawing between ticks.
void probedBodySystem(Scene& scene, Occupancy& occ, float dt);

// Outlines the held cells on the ground (debug draw) while occ_draw is on.
void drawOccupancy(const Occupancy& occ);

} // namespace dangine
