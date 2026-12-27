#pragma once
// Squadfare's keys as engine bindings (dangine/bindings.h): each a cvar (sf_key_*) holding a key
// name, listed and rebindable in Quick Edit's Controls window (and the engine menu's Settings >
// Controls), saved with the settings. The defaults are the source's input map (project.godot):
//   fire Mouse 1 (left_click), jet Mouse 2 (right_click), dodge Mouse 5 (dodge: mouse button 9, the
//   forward side button), melee F (melee_attack), placement Mouse 4 (place_mode: button 8, the back
//   side button), interact E (interact), camera turn Q (camera_rotate), next / previous gun = and - (next_weapon,
//   prev_weapon), zoom T / G (zoom_in, zoom_out), finer / chunkier texels Y / H (t_up, t_down).
// The code reads them through KeyCvar (key_cvar.h) by these names.
namespace squadfare {

// Once, early in the game's init (before anything reads an sf_key_* cvar).
void registerGameKeys();

} // namespace squadfare
