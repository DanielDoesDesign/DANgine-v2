#pragma once
// Squadfare's Place panel (the game's colour, in Quick Edit and the studio): the presets a placed
// thing takes, then a thumbnail palette of the game's prefabs in their folders (Buildings, Vehicles,
// Weapons, Spawns, Props, Foliage, Showcase) from the engine's Editor::placePalette. The engine's own
// prefabs (lights, primitives) are in the editor's Place panel.
//
// Presets: Team (none, 1 allies, 2 enemies) goes into every placed entity whose prefab has a "team"
// param (buildings, flags, the bike, showcase mobs), so a base goes down for one side. Placed things
// snap to the tile under the cursor (the game's entity grid).
#include <dangine/editor/editor_host.h>

namespace squadfare {

void addPlacePanel(dangine::EditorLayer& layer);

} // namespace squadfare
