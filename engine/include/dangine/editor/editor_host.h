#pragma once
// The level editor as the engine's tool over a running game (game.h). A game's debug executables
// run through runGameWithEditor instead of runGame: the same game, with the editor a key away.
//
//   In game (EditorStart::Game): F4 pauses the game and opens the in-game edit mode on the live
//   level, over the game's own view (its camera leaves its rig and is free: editor_view.h); F4 again
//   hands the game back where you left it, the player where it stood. Edits go into the level
//   document (Ctrl+S saves it, never the game's runtime state) and into the live level.
//   F10 opens the studio from the game: the game stops and the studio starts as if launched, the
//   level loaded again from its file.
//   The studio (EditorStart::Studio): the panelled editor (tools, outliner, properties, views).
//   F4 plays the level from its player start; F4 or Esc in play goes back to the studio, the
//   camera where it was and the level rebuilt from the document.
//
// The game's own part in the editor is its EditorLayer, built in its game/<name>/src/editor/.
#include <dangine/editor/editor.h>
#include <dangine/game.h>

#include <functional>

namespace dangine {

// The game's additions to the editor: the opt-in modules it wants, its marks and property panels,
// and its settings.
struct EditorLayer {
    unsigned modules = 0; // edmod bits (editor_tools.h); 0: the core only
    // The studio's 3D viewport home camera mode (editor_view.h); in game (F4) it is always the game's
    // own view. The fly key switches to Fly and back. A game with an iso view picks Iso.
    EditorViewMode studioView = EditorViewMode::Fly;
    EditorHooks hooks;
    // addEditorSetting / addEditModeOverride calls: run before the editor settings load.
    std::function<void()> addSettings;
};

enum class EditorStart { Game, Studio };

// Runs `game` with the editor as its tool (the command line as dangine::run). The studio opens
// maximized with its own ImGui layout file unless `run.app` says otherwise.
int runGameWithEditor(Game& game, EditorLayer layer, EditorStart start, GameRun run, int argc, char** argv);

} // namespace dangine
