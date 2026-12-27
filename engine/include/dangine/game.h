#pragma once
// A game as the engine runs it (docs/GAME_LAYOUT.md). The engine's host owns the main loop, the
// scene and the player; the game is a layer on them: it registers its prefabs, hooks and commands,
// loads its first level, and then updates and draws the game each frame.
//
// A tool (GameTool) can switch in over the running game: the level editor in debug builds
// (dangine_editor's runGameWithEditor). While it is active the game holds still and the tool runs;
// when it lets go the game carries on from where it was. The engine names no tool: a release build
// is the same game run with no tool at all.
//
//   class MyGame final : public dangine::Game { ... };
//   int main(int argc, char** argv) { MyGame g; return dangine::runGame(g, {.app = {.title = "Mine"}}, argc, argv); }
#include <dangine/app.h>
#include <dangine/camera.h>

#include <optional>
#include <string>

namespace dangine {

class Input;
class Player;
struct Scene;

// What the host hands the game and its tool: the scene (registry, world, hooks), the player
// (body and camera) and the renderer. The host owns them for the whole run.
struct GameContext {
    Scene& scene;
    Player& player;
    Renderer& renderer;
};

// The game layer: everything the final game plays, and nothing of the editor.
// How Game::render draws a frame.
enum class GameView { Play, Edit, Tool, PixelTool };

class Game {
public:
    virtual ~Game() = default;
    // After the engine's own registrations (bindings, scene commands, tools and watches): register
    // the game's prefabs, hooks, commands and watches, and load the first level. False quits.
    virtual bool init(GameContext& ctx) = 0;
    // One tick of the game: dt is always kTickSeconds (app.h); not while a tool is active. The host
    // has just noted where the movers stand (poseSnapshotSystem), so draw them with shownTransform.
    virtual void update(float dt) = 0;
    // Draws the frame from `camera` (blended between ticks), as `view` says:
    //   Play  the scene's active view (activeViewCamera: the scene's activeCamera, else the player's
    //         first person), with the HUD;
    //   Edit  the editor's F4 mode over the game's own view: the same picture as in play (a game with
    //         its own way of drawing, say a pixel camera, keeps it), no HUD, the debug overlays on;
    //   PixelTool  a tool's orthographic camera with its viewport's pixel view on (the studio's iso
    //         view): drawn the game's own pixel way (a pixel camera's viewFrom), sized by that
    //         camera; a game without one draws it as Tool;
    //   Tool  through a tool's own camera (the editor's fly camera, the studio's views): the world as
    //         the editor shows it, no HUD or view model.
    // A game drawing through a camera of its own puts it in Scene::drawnCamera (the editor picks with it).
    virtual void render(FrameContext& frame, const Camera& camera, GameView view) = 0;
    virtual void imgui() {}                              // the game's ImGui windows (not while editing)
    virtual bool onEscape() { return false; }            // as App::onEscape, in play
    virtual bool wantsMouseCapture() const { return true; } // as App::wantsMouseCapture, in play
    virtual bool freeCursor() const { return false; }       // in play: Input::setFreeCursor (aimed with the mouse)
    virtual std::string perfContext() const { return {}; }
    // The console's `help` header for the game's own commands.
    virtual std::string helpHeader() const { return {}; }
};

// Something the host switches to over the running game (the level editor). Only the host calls it.
class GameTool {
public:
    virtual ~GameTool() = default;
    // After the engine's registrations, before Game::init: the tool's own commands, cvars, watches.
    virtual void attach(GameContext& ctx) = 0;
    // The first update, the game's level loaded: a tool that starts in charge (the studio) begins here.
    virtual void start() {}
    virtual bool active() const = 0;     // the game holds still while true
    virtual void toggle() = 0;           // the edit key (F4): switch in, or hand the game back
    virtual void openStudio() {}         // the studio key (F10): the heavy editor, the game stopped
    virtual void update(Input& in, float dt) = 0; // instead of Game::update while active
    virtual void render(Renderer& r) = 0;         // after the game drew the world, while active
    virtual void renderInPlay(Renderer&) {}       // after the game drew the world, while not active (views the tool left on)
    virtual void imgui() = 0;                     // every frame (a tool may show a window in play)
    virtual ScreenRect sceneArea() const { return {}; }
    // The camera the game draws through while the tool is active (GameView::Tool); none: the game's
    // own view (GameView::Edit: the tool moves the game's camera, the game does not run).
    virtual std::optional<Camera> viewCamera() const { return std::nullopt; }
    virtual bool showsFrame() const { return false; }
    // The viewport of viewCamera() wants the game's pixel way (GameView::PixelTool).
    virtual bool pixelView() const { return false; }
    virtual bool wantsMouseCapture() const { return false; }
    // Escape while active, or while the tool holds the game in a mode of its own: true if taken.
    virtual bool onEscape() { return false; }
    virtual float idleWaitSeconds() const { return 0.0f; }
    virtual bool devOverlayKey() const { return true; } // false: F1 is the tool's
};

// How to run a game.
struct GameRun {
    AppConfig app;
    GameTool* tool = nullptr; // the editor in debug builds; none in release
};

// Runs `game` until quit on the engine's host (the command line as dangine::run). Returns the exit code.
int runGame(Game& game, const GameRun& run, int argc, char** argv);

} // namespace dangine
