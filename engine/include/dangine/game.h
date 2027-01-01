#pragma once
// A game as the engine runs it (docs/GAME_LAYOUT.md, docs/engine/scenes.md). The engine's host owns
// the main loop, the player and the scene state machine; the game registers its game-wide things
// (commands, cvars, data) and its scene states, and names the one to enter first. Each state builds
// and runs its own scene: a level, a menu, credits. Nothing assumes a scene exists.
//
// A tool (GameTool) can switch in over the running game: the level editor in debug builds
// (dangine_editor's runGameWithEditor). While it is active the states hold still and the tool runs
// on the current scene; when it lets go the game carries on from where it was. The engine names no
// tool: a release build is the same game run with no tool at all.
//
//   class MyGame final : public dangine::Game { ... };
//   int main(int argc, char** argv) { MyGame g; return dangine::runGame(g, {.app = {.title = "Mine"}}, argc, argv); }
#include <dangine/app.h>
#include <dangine/camera.h>
#include <dangine/scene_machine.h>

#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace dangine {

class Input;
class Player;
struct Scene;

// What a tool asks the host to start (GameTool::takeStart): a level, through Game::prepareLevel.
struct GameStart {
    std::string level;
    bool direct = false; // straight into the level, no loading screen
    std::string json;    // the level to load instead of its file, once (the studio's unsaved edits)
    // Cvars the game sets once the level is in, after its own start values (a tab's camera zoom: pc_zoom).
    std::vector<std::pair<std::string, std::string>> settings;
};

// What the host hands the game and its tool: the scene state machine, the player (body and camera)
// and the renderer. The host owns them for the whole run.
struct GameContext {
    SceneMachine& scenes;
    Player& player;
    Renderer& renderer;
    // The level the editor works on: the current state's scene when it is editable (a level); null
    // for a menu, a loading screen, the intro (SceneState::editable). A state keeps its own scene.
    Scene* scene() const {
        const SceneState* top = scenes.currentState();
        return top && top->editable() ? scenes.currentScene() : nullptr;
    }
};

// The game layer: everything the final game plays, and nothing of the editor.
class Game {
public:
    virtual ~Game() = default;
    // After the engine's own registrations (bindings, scene commands, tools and watches): register
    // the game's commands, cvars and watches, and its scene states on ctx.scenes. False quits.
    virtual bool init(GameContext& ctx) = 0;
    // The state entered first (after the engine's intro).
    virtual std::string firstState() const = 0;
    virtual void imgui() {} // game-wide ImGui windows (not while editing); a state has its own
    virtual std::string perfContext() const { return {}; }
    // The console's `help` header for the game's own commands.
    virtual std::string helpHeader() const { return {}; }
    // A tool starts the game on `start.level` (the studio's level picker, a tab's own level): the state to
    // enter for it, the game ready to fill it with that level (`direct`: straight in, no loading screen;
    // `settings`: set once the level is in). Empty: it cannot.
    virtual std::string prepareLevel(const GameStart& start) { (void)start; return {}; }
};

// Something the host switches to over the running game (the level editor). Only the host calls it.
class GameTool {
public:
    virtual ~GameTool() = default;
    // After the engine's registrations, before Game::init: the tool's own commands, cvars, watches.
    virtual void attach(GameContext& ctx) = 0;
    // The first update, the game's level loaded: a tool that starts in charge (the studio) begins here.
    virtual void start() {}
    // The scene the current state works on changed (null: none). The host calls it before any other
    // call that frame.
    virtual void setScene(Scene*) {}
    // It takes charge from the start (the studio): the engine's intro is skipped.
    virtual bool startsActive() const { return false; }
    virtual bool active() const = 0;     // the game holds still while true
    virtual bool simulates() { return false; } // while active, the game runs on anyway (the studio's Brain tab: Run)
    // While active, the game plays inside one of the tool's panels (the studio's Play on a game view): it
    // updates, draws its own view (GameView::Play: its camera, its HUD) and has the free cursor, as in play.
    virtual bool playsInView() const { return false; }
    // While active, whether the game draws its HUD (SceneFrame::hud): a tab's view may show the game without it.
    virtual bool hudShown() const { return true; }
    virtual void toggle() = 0;           // the edit key (Tab): switch in, or hand the game back
    virtual void openStudio() {}         // the studio key (F4): the heavy editor, the game stopped
    virtual void update(Input& in, float dt) = 0; // instead of the states' update while active
    virtual void render(Renderer& r) = 0;         // after the states drew the world, while active
    virtual void renderInPlay(Renderer&) {}       // after the game drew the world, while not active (views the tool left on)
    virtual void imgui() = 0;                     // every frame (a tool may show a window in play)
    // Before start(), for a tool that starts in charge (startsActive): its frame while the game's first
    // level loads (the studio's shell, the loading screen in its 3D view). updateShell before the
    // frame's ImGui (a game update), imguiShell in it; every frame until start.
    virtual void updateShell() {}
    virtual void imguiShell() {}
    // Its own sub-viewports while in its shell (the studio's tabs that need no level: a bench, a
    // preview), each frame before start.
    virtual void renderShell(Renderer&) {}
    // A tool in charge from the start that boots to its shell with no game (the studio's level picker):
    // the host enters no state until takeStart asks for one.
    virtual bool waitsForLevel() const { return false; }
    // Asked by the host every frame: a level to start now (a running game is stopped first), and
    // whether to stop the running game (every state leaves, its scene freed; the shell again).
    virtual std::optional<GameStart> takeStart() { return std::nullopt; }
    virtual bool takeStop() { return false; }
    virtual void stopped() {} // after the host stopped the game: the tool is back to its shell
    virtual ScreenRect sceneArea() const { return {}; }
    // False while the tool shows no viewport (the studio on a tab without a 3D view): the host then
    // draws neither the world nor the screen helpers, and the engine renders no picture (App::viewportShown).
    virtual bool viewportShown() const { return true; }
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
