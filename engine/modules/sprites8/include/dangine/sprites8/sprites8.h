#pragma once
// dangine_sprites8: characters drawn from 8-direction (or 6) sheets (sheet.h) that turn with the
// camera, animated by action, in up to two layers (legs and torso). The module picks the frame; the
// core's SpriteVisual draws it (facing mode, depth offset, flash, lighting, the editor's marks).
//
//   registerSprites8(scene);                                     // the game's init: watches, commands
//   reg.add<Sprite8>(e, {.sheet = loadSheet(renderer, "assets/sprites/x.json")});
//   sprites8System(scene, dt, cameraYawFromDir(rigDir));         // every tick, after movement
#include <dangine/scene.h>
#include <dangine/sprites8/direction.h>
#include <dangine/sprites8/sheet.h>

#include <string>
#include <string_view>

namespace dangine::sprites8 {

// A character drawn from a sheet. The game sets the inputs; sprites8System writes the rest.
struct Sprite8 {
    const Sheet* sheet = nullptr;   // the body (or the legs)
    const Sheet* overlay = nullptr; // optional: drawn over it on the same quad (the torso), same actions
    std::string action = "idle";    // a name in the sheet; a missing one plays "idle" (or the first)
    float facingYaw = 0.0f;         // the way it faces in the world, radians (+ turns left, 0 north)
    // Written by sprites8System:
    std::string playing;            // the action running (a change restarts the clock)
    float clock = 0.0f;             // seconds into it
    Dir dir = Dir::Down;            // the direction shown
    int row = -1, frame = 0;        // the sheet's cell
    bool finished = false;          // a one-shot action (loop false) is on its last frame
};

// The cell to show and what it shows.
struct Pick {
    const Action* action = nullptr; // nullptr: the sheet has no actions
    Dir dir = Dir::Down;
    int row = -1, frame = 0;
    bool finished = false;
};

// The cell for `action` `clock` seconds in, facing `facingYaw`, seen along `cameraYaw` (pickDir,
// with `previous` for the 6-direction sheets). Looping actions wrap; one-shot ones hold the last.
Pick pickFrame(const Sheet& sheet, std::string_view action, float clock, float facingYaw, float cameraYaw, Dir previous);

// Advances every Sprite8 by `dt` and writes its cell into the entity's SpriteVisual (texture, frame,
// size and lift from the sheet; one is added, camera-facing, if missing). `cameraYaw` is the view's
// direction (Camera::yaw, or cameraYawFromDir of the rig's 0..7).
void sprites8System(Scene& scene, float dt, float cameraYaw);

// The module's watches (sp8_*, about the player entity's Sprite8) and commands (sp8_action, sp8_face).
void registerSprites8(Scene& scene);

} // namespace dangine::sprites8
