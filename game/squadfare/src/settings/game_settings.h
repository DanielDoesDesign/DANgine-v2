#pragma once
// Squadfare's game settings: game-wide values the studio sets for every build (not a player's
// options), kept in assets/data/game_settings.json as cvars. The studio's Squadfare panel edits them
// and saveGameSettings writes the file next to the executable and in the source tree.
//
//   sf_zoom_min, sf_zoom_max   the play camera's zoom range (pixel camera levels, inside -2..1)
//   sf_zoom_default            the zoom a level starts at

namespace squadfare {

// Registers the cvars and loads the file (call before the command line is read: "+cvar" wins).
void registerGameSettings();
bool saveGameSettings();

} // namespace squadfare
