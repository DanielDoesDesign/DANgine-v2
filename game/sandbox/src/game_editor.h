#pragma once
// The sandbox's part in the level editor: how monsters and pickups show in the ortho views, the
// chest's loot-table panel, and the game's options in Editor settings.
#include <dangine/editor/editor.h>

dangine::EditorHooks sandboxEditorHooks();
// Look speed and field of view (the editor's own copies), and god mode and frozen monsters while
// editing (edit-mode overrides of sb_god and sb_freeze_ai). After registerEditorSettings, before loading them.
void registerSandboxEditorSettings();
