#pragma once
// The studio's workspaces (docs/design/STUDIO.md): helpers for a tab's own dock space, and the hook
// an opt-in module or the game fills to give the studio one of its tabs (the particles module's
// Effects tab, Squadfare's Weapons tab), so the editor links neither.
//
//   setStudioWorkspace("Effects", {.workspace = [](ImGuiViewport* vp, Renderer* r) { ... }, .hint = "Effects: ..."});
#include <dangine/game.h>

#include <functional>
#include <optional>
#include <string>
#include <string_view>

struct ImGuiViewport;
typedef unsigned int ImGuiID;
typedef int ImGuiWindowFlags;

namespace dangine {

class Renderer;
struct Scene;

// A workspace's panel: docked, no close button (the tab owns its panels).
void studioPanel(const char* name, const std::function<void()>& body, ImGuiWindowFlags flags = 0);
// The dock space of a tab over `vp`; `build` lays it out the first time (a layout from editor_layout.ini
// stays). `checked` is the caller's flag (a static), set after the first call.
ImGuiID studioDock(ImGuiViewport* vp, const char* id, bool& checked, const std::function<void(ImGuiID)>& build);

// Where the studio goes when you leave a tab that ran its own game for the Level tab again.
enum class TabReturn {
    Document, // the Level tab's level again, with its unsaved edits, undo and camera (the default)
    File,     // the Level tab's level again, as its file has it
    Picker,   // no game: the level picker
};
// A tab that runs the game itself (a small level of its own): switching to it stops the running game
// and starts `start`; the Level tab gets its level back by `back`. One game at a time.
struct StudioGame {
    GameStart start;
    TabReturn back = TabReturn::Document;
    bool autoPlay = false; // the tab's game view plays as soon as the tab shows (studioGameView's Play)
    bool hud = true;       // the game's HUD in the tab's view
    // false: the tab's game starts as the tab shows (the Playground). true: only when the tab asks
    // (studioLaunchTabGame: a Launch button in its panel); until then the running game stays as it was.
    bool onButton = false;
    std::function<void(GameStart&)> prepare; // fills `start` just before each start (settings from the tab's panels)
};

struct StudioWorkspace {
    std::function<void(ImGuiViewport* vp, Renderer* renderer)> workspace; // the tab's panels, each frame it shows
    // The tab's sub-viewports (its preview, its bench), each frame it shows: called during the frame's
    // render, before the panels (ImGui), so a panel shows what this drew (Renderer::beginSubViewport).
    // `game`: the level's scene (null before one loads).
    std::function<void(Renderer& renderer, Scene* game)> render;
    std::string hint;                                                    // the studio's hint bar on the tab
    std::function<std::string()> describe;                               // its state, for MCP (ed_effects, ed_weapons)
    std::optional<StudioGame> game; // the tab runs the game on a level of its own (show it with studioGameView)
};
// Fills the studio tab named `tab` ("Effects", "Weapons"); the tab shows a note until something does.
void setStudioWorkspace(std::string tab, StudioWorkspace workspace);
const StudioWorkspace* studioWorkspace(std::string_view tab); // null: nothing registered it
// The running game's picture in the current panel, `width` x `height` (0: the room left), from inside a
// workspace's panels: the game's frame is made at that size and the engine renders the game only while
// a tab shows it (one tab at a time). False when there is no frame to show (no game yet).
// `input` false: a preview that never takes the mouse or keys, even while it plays (what moves in it
// comes from a script); true: a click gives it the keys, the mouse over it is the game's.
bool studioGameView(float width = 0.0f, float height = 0.0f, bool input = true);
// The contents of one of the game's existing editor panels (a Quick Edit / Level tab panel, by its id:
// Squadfare's "game_view"), drawn as they are there, inside a workspace's panel. False: no such panel.
bool studioGamePanel(const char* id);
// The current tab's game (StudioWorkspace::game, onButton): asks for it to start now, the running game
// stopped first. And whether the running game is the current tab's (started, or starting).
void studioLaunchTabGame();
bool studioTabGameRunning();

} // namespace dangine
