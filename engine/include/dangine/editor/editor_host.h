#pragma once
// The level editor as the engine's tool over a running game (game.h). A game's debug executables
// run through runGameWithEditor instead of runGame: the same game, with the editor a key away.
//
//   One flow; the studio executable is the same game flagged to start in the studio.
//   In the game: Tab opens the quick edit mode on the live level, over the game's own view (its
//   camera leaves its rig and is free: editor_view.h); Tab again hands the game back where you left
//   it, the player where it stood. Edits go into the level document (Ctrl+S saves it, never the
//   game's runtime state) and into the live level.
//   F4 stops the game and opens the studio (the panelled editor): back to the studio it came from,
//   its document and camera, or the first time as if launched, the level loaded from its file.
//   In the studio: Tab plays the level from its player start; from there it is the game (Tab the quick
//   edit mode, F4 the studio again).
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
    // The studio's 3D viewport home camera mode (editor_view.h); in game (Tab) it is always the game's
    // own view. The fly key switches to Fly and back. A game with an iso view picks Iso.
    EditorViewMode studioView = EditorViewMode::Fly;
    // The 3D viewport's pixel view at first (ed_pixel_view; View > Pixel view): an orthographic
    // camera drawn the game's pixel way (GameView::PixelTool). The fly camera never is.
    bool pixelView = false;
    EditorHooks hooks;
    // Tab's Quick Edit: what it does beyond pausing under its menu bar (editor.h). Empty: only that.
    QuickEdit quickEdit;
    // The studio's floating panels of the game (its View menu ticks them): studio only.
    std::vector<StudioPanel> studioPanels;
    // addEditorSetting / addEditModeOverride calls: run before the editor settings load.
    std::function<void()> addSettings;
};

enum class EditorStart { Game, Studio };

// Runs `game` with the editor as its tool (the command line as dangine::run). The studio opens
// maximized with its own ImGui layout file unless `run.app` says otherwise.
int runGameWithEditor(Game& game, EditorLayer layer, EditorStart start, GameRun run, int argc, char** argv);

} // namespace dangine
