#pragma once
// The studio's floating Squadfare panel (View > Squadfare): the game settings
// (settings/game_settings.h), written to assets/data/game_settings.json as each edit is let go.

namespace dangine {
struct EditorLayer;
}

namespace squadfare {

void addGameSettingsPanel(dangine::EditorLayer& layer);

} // namespace squadfare
