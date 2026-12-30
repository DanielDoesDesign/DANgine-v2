#pragma once
// The frame's stages (docs/design/RENDER_PIPELINE.md), from bottom to top. The game is A + B; C and D
// are development only.
//
//   A  sub-viewport  open    sky, world, sprites, pixel 2d     the low-res (or full-res) picture
//   B  viewport      open    picture, smooth sprites, overlays, hud     what a release build shows
//   C  debug         fixed   world debug, screen debug, dev tools ui      (dev_stages.h)
//   D  editor        fixed   editor overlay, editor ui                    (dev_stages.h)
//
// Each stage's work runs in a profiler zone named after it, so the game is measured apart from debug
// and the editor. A and B are open: a game or a module adds its own stage and runs its work inside its
// zone (DANGINE_ZONE(render::stageName(id))). C and D cannot be added to. `r_stages` lists every stage.
#include <dangine/render/dev_stages.h>

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace dangine::render {

enum class Group { SubViewport, Viewport, Debug, Editor };
char groupLetter(Group g);      // 'A', 'B', 'C', 'D'
const char* groupName(Group g); // "sub-viewport", "viewport", "debug", "editor"

using StageId = std::uint32_t; // 0: none

struct Stage {
    StageId id = 0;
    Group group = Group::SubViewport;
    int order = 0;         // within the group: lower first
    const char* name = ""; // kept for the program's life (a profiler zone keeps its name by pointer)
    std::string owner;     // who added it: "engine", a module, the game
    bool builtIn = false;  // the engine's own: changed by the plan's steps, not at run time
};

namespace stage { // the built-in A and B stages' names: the profiler zones their work runs in
inline constexpr const char* kSky = "sky";
inline constexpr const char* kWorld = "world";
inline constexpr const char* kSprites = "sprites";
inline constexpr const char* kPixel2d = "pixel 2d";
inline constexpr const char* kPicture = "picture";
inline constexpr const char* kSmoothSprites = "smooth sprites"; // pixelcam's trick for smooth motion
inline constexpr const char* kOverlays = "overlays"; // world-anchored 2D (health bars, prompts) under the hud
inline constexpr const char* kHud = "hud";
} // namespace stage

// Adds a stage to A or B, and logs it (group, name, order, owner). Refused, with a guard, for C or D,
// an empty name, a name already used, or an order already taken in its group: returns 0.
StageId addStage(Group group, std::string_view name, int order, std::string_view owner);
// Removes a stage added with addStage. Refused, with a guard, for a built-in stage or an unknown id.
bool removeStage(StageId id);
// Every stage: A, B, C, D, each by order.
std::vector<Stage> stages();
// A stage's name, for its profiler zone ("" for an unknown id).
const char* stageName(StageId id);
// The stage with this name, or 0.
StageId findStage(std::string_view name);

// Shown or hidden in the view (the scene tree's eyes; not saved, nothing changes in the game). A hidden
// stage draws nothing: the backend checks its built-in stages, and a game checks the stages it added
// (if (render::stageShown(myStage)) ...). C has one switch, r_debug_draw; D one, its editor overlay
// stage. False for an unknown id.
bool setStageShown(StageId id, bool shown);
// One load: cheap enough for every draw. True for an unknown id.
bool stageShown(StageId id);

// The `r_stages` console command; the engine calls it at start.
void registerStageCommands();

} // namespace dangine::render
