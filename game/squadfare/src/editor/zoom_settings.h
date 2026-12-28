#pragma once
// The View panel's zoom section (Quick Edit's and the studio's): the camera's zoom now, and the game
// settings for the play camera (settings/game_settings.h): its zoom range, the zoom a level starts
// at and the resolution cap, written to assets/data/game_settings.json as each edit is let go.

namespace dangine {
class Editor;
}

namespace squadfare {

void zoomSettingsUi(dangine::Editor& ed);

} // namespace squadfare
