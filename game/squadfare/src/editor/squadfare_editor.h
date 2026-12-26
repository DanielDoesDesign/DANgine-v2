#pragma once
// Squadfare's editor layer: its additions to the engine's editor (marks, property panels,
// settings). Linked only into debug builds (DANGINE_EDITOR); the game layer never includes it.
#include <dangine/editor/editor_host.h>

namespace squadfare {

// The layer, and the editor saving levels to the source tree as well as next to the game.
dangine::EditorLayer editorLayer();

} // namespace squadfare
