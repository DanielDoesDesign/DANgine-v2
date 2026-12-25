#pragma once
// The level editor from the console and MCP: the `edit` command (every edit the panels make) and
// the ed_* watches (what the editor is doing, what is selected, the gizmo), so tests and scripts
// drive and check it without a mouse.
#include <dangine/editor/editor.h>

namespace dangine {

// Once, at start-up; `editor` must outlive the console.
void registerEditorCommands(Editor& editor);

} // namespace dangine
