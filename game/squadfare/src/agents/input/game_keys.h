#pragma once
// Squadfare's input actions (dangine/bindings.h, docs/design/INPUT.md): each a key and a controller
// button (cvars sf_key_* and sf_key_*_pad), rebindable in the studio's Settings > Game controls and
// saved with the editor settings. The engine turns them into the local player's commands each tick
// (dangine/input_commands.h); those reach the player's agent through its intent (the actions with an
// intent name: shoot, jet, dodge, melee, place, interact, store, next_gun, prev_gun), and the
// player's camera reads the rest from the player's actions (gameActions).
// The keys are the source's input map (project.godot):
//   fire Mouse 1 (left_click), jet Mouse 2 (right_click), dodge Mouse 5 (dodge: mouse button 9, the
//   forward side button), melee F (melee_attack), placement Mouse 4 (place_mode: button 8, the back
//   side button), interact E (interact), camera turn Q (camera_rotate), next / previous gun = and - (next_weapon,
//   prev_weapon), zoom T / G (zoom_in, zoom_out), finer / chunkier texels Y / H (t_up, t_down).
// The controller buttons are ours (the source had none).
#include <array>
#include <dangine/bindings.h>

namespace squadfare {

// Once, early in the game's init.
void registerGameKeys();

// The actions the player itself reads (not its agent): its camera's.
struct GameActions {
    dangine::Action turnCamera = -1, zoomIn = -1, zoomOut = -1, resUp = -1, resDown = -1;
    std::array<dangine::Action, 3> slot{-1, -1, -1}; // sf_key_slot_1..3 (the HUD's slot buttons press them too)
};
const GameActions& gameActions();

} // namespace squadfare
