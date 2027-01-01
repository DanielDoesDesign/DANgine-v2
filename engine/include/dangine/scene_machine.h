#pragma once
// The scene state machine (docs/design/SCENE_STACK.md; DANgine v1's StateStack): the states a run
// goes through (an intro, a menu, loading, a level, paused) and the scene each one runs.
//
// The engine owns the machine; the states are registered by whoever owns them (the engine's intro,
// the game's menu and levels). A running state owns its own Scene, made when it is entered and
// freed when it is left, so nothing assumes a scene exists: currentScene() may be null.
//
// - As v1: each state is a class, made by its factory every time it is entered and destroyed when
//   it is left, so it can own its scene's context (a level's grids, a menu's selection), which dies
//   with it. A state uncovered (resumed from paused) is the same object, as it was.
// - go(name) asks for a transition. It is checked at once (the state exists; `allow` lists it from
//   the current state, when the current state lists any) and applied by apply(), between frames:
//   the states left are exited (top first) and their scenes freed (unloadLevel first: a level's jobs
//   and meshes go with it), then the new state is entered.
// - A state marked `over` (paused) is entered on top of the current one, which stays in memory,
//   frozen (not updated) but still drawn beneath. Going from it back to the state beneath resumes
//   that one; going anywhere else leaves both.
// - A state with `ownsScene` false makes no scene: it works on the one beneath (paused works on the
//   level's), and currentScene() is that one.
//
//   class LevelState final : public SceneState { void enter(Scene& s) override { ... } };
//   SceneMachine m;
//   m.add<LevelState>({.name = "level"});
//   m.add<PausedState>({.name = "paused", .over = true, .ownsScene = false});
//   m.allow("level", {"paused"});
//   m.allow("paused", {"level", "menu"});
//   m.go("level"); m.apply();
#include <dangine/app.h>
#include <dangine/camera.h>

#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace dangine {

struct Scene;
struct RegistrationScope;

// How a frame is drawn (the host picks it from the tool's state):
//   Play       the scene's active view, with the HUD;
//   Edit       the editor's Tab mode over the state's own view: the same picture as in play (a state
//              with its own way of drawing, say a pixel camera, keeps it), no HUD, debug overlays on;
//   PixelTool  a tool's orthographic camera with its viewport's pixel view on (the studio's iso view):
//              drawn the state's own pixel way, sized by that camera; a state without one draws Tool;
//   Tool       through a tool's own camera (the editor's views): the world as the editor shows it.
enum class GameView { Play, Edit, Tool, PixelTool };

// A frame as a state draws it: the engine's frame, the camera (blended between ticks) and the view.
// A state drawing through a camera of its own puts it in Scene::drawnCamera (the editor picks with it).
struct SceneFrame {
    FrameContext& frame;
    Camera camera;
    GameView view = GameView::Play;
    bool input = true; // the states above let input through to this one (else Input is muted while it draws)
    bool hud = true;   // the game's HUD drawn (a tool's view may show the game without it: GameTool::hudShown)
};

// One entry of a state: made when it is entered, destroyed when it is left. Each hook gets its scene
// (or the one beneath, when it owns none).
class SceneState {
public:
    virtual ~SceneState() = default;
    virtual void enter(Scene&) {}                 // build into the new scene
    virtual void exit(Scene&) {}                  // before the scene is freed (or uncovered)
    virtual void update(Scene&, float /*dt*/) {}  // a tick, the top state only (not while a tool is active)
    virtual void render(Scene&, SceneFrame&) {}   // every running state, bottom first
    // The top state only:
    virtual void imgui(Scene&) {}                        // every frame, not while a tool is active
    virtual bool onEscape(Scene&) { return false; }      // true if taken
    virtual bool wantsMouseCapture() const { return false; } // as App::wantsMouseCapture
    virtual bool freeCursor() const { return false; }    // Input::setFreeCursor (aimed with the mouse)
    // Does the editor work on this state's scene (a level)? False: a menu, a loading screen, the
    // intro; the editor lets go of the scene and Tab / F4 do nothing.
    virtual bool editable() const { return true; }

    // DANgine v1's filters, read from the top state down: what this state lets through to the states
    // beneath it. The defaults suit a state over another (paused): the one beneath is drawn, frozen
    // and deaf. A transparent overlay that lets play go on returns true from the first two.
    virtual bool updatesBelow() const { return false; } // the states beneath tick too
    virtual bool inputBelow() const { return false; }   // the states beneath read input (else muted for them)
    virtual bool drawsBelow() const { return true; }    // the states beneath are drawn (false: this covers the screen)
};

// A state as registered: its name, how it sits, and its factory.
struct SceneStateKind {
    std::string name;
    bool over = false;     // entered on top of the current state, which stays beneath (frozen, drawn)
    bool ownsScene = true; // false: no scene of its own, it works on the one beneath
    std::function<std::unique_ptr<SceneState>()> make;
};

class SceneMachine {
public:
    SceneMachine();
    ~SceneMachine();
    // Every running state exits and its scene goes, top first (the stack ends empty). The host calls
    // it at shutdown while the renderer still lives: a level's meshes are freed through it.
    void leaveAll();
    SceneMachine(const SceneMachine&) = delete;
    SceneMachine& operator=(const SceneMachine&) = delete;

    // Registers a state (a second with the same name replaces it). False for an empty name or no factory.
    bool add(SceneStateKind kind);
    // The same with T's default constructor as the factory.
    template <class T> bool add(SceneStateKind kind) {
        kind.make = [] { return std::make_unique<T>(); };
        return add(std::move(kind));
    }
    bool has(std::string_view name) const;
    // The states `from` may go to. A state that lists none may go to any.
    void allow(std::string_view from, std::vector<std::string> to);
    // Runs on every scene the machine makes, before the state's enter (the host: renderer, player).
    std::function<void(Scene&)> prepare;

    // Asks for a transition, applied by apply(). False (and logged) when the state is unknown or the
    // current state does not allow it; a later request replaces an earlier one not yet applied.
    bool go(std::string_view name);
    // Applies the request, if any; between frames. A state entered may ask for the next at once (a
    // level asking for its loading screen): that one is applied too. True when a transition happened.
    bool apply();

    // The top state's update, and down the stack while each lets updates through (updatesBelow).
    void update(float dt);
    // The running states drawn (down from the top while each drawsBelow), bottom first; Input muted
    // for those a state above filters input from (inputBelow).
    void render(SceneFrame& frame);
    // The top state's imgui and escape (false with none running).
    void imgui();
    bool onEscape();

    // The top state's name ("" when none runs); the request not yet applied ("" when none).
    const std::string& current() const;
    const std::string& pending() const { return pending_; }
    // The scene the top state works on (its own, or the nearest beneath); null when none runs.
    Scene* currentScene() const;
    // The top state's object (null when none runs), for the game to reach its own state.
    SceneState* currentState() const { return running_.empty() ? nullptr : running_.back().state.get(); }
    // The running states, bottom first.
    std::vector<std::string> running() const;
    // Is a scene drawn this frame? False when nothing runs, or the lowest state drawn owns no scene (a
    // loading screen covering the level it builds): the host then leaves the scene's helpers out.
    bool drawsScene() const;

private:
    struct Running {
        const SceneStateKind* kind;
        std::unique_ptr<Scene> scene;      // null when the state owns none (declared first: freed last)
        std::unique_ptr<SceneState> state; // freed before its scene
        std::unique_ptr<RegistrationScope> registered; // the commands and watches its enter registered
    };
    const SceneStateKind* find(std::string_view name) const;
    bool allowed(std::string_view from, std::string_view to) const;
    Scene* sceneAt(size_t index) const; // the scene the state at `index` works on
    void leaveTop();
    bool applyOne();

    std::vector<std::unique_ptr<SceneStateKind>> kinds_;
    std::vector<std::pair<std::string, std::vector<std::string>>> allows_;
    std::vector<Running> running_;
    std::string pending_;
};

// The scene the running host's current state works on (null: none, as in the intro or a menu
// without one). Engine and game commands, tools and watches registered once look it up each time
// instead of holding a scene. The host sets the source (its machine's currentScene).
Scene* activeScene();
void setActiveSceneSource(std::function<Scene*()> source);
// activeScene(), or null with "no scene is running" added to `out` (for console commands and tools).
Scene* activeSceneOr(std::string& out);

// Console commands on `machine`: `scenes` (the running states, bottom first, and any request) and
// `scene_go <name>` (asks for a transition). One machine at a time: the latest registered.
void registerSceneMachineCommands(SceneMachine& machine);

} // namespace dangine
