#pragma once
// Level editor, in game: the edit key (Tab, Settings > Controls) flies the camera through the level
// with the game paused. The level file's JSON is the document: every edit changes it and the level
// is rebuilt from it in memory (entities move on screen at once; the rebuild follows when the edits
// pause). Ctrl+S writes it back to assets/maps (the source tree and the copy next to the game).
//
// Tools are data (editor_tools.h: how to add one). The panel shows only those that apply to the
// level, grouped, each with its key (1-9 in panel order): Select (click an entity or block; arrows
// nudge, R rotates, Delete, Ctrl+D duplicates), Place (click to drop the chosen prefab), Wall /
// Floor (dungeon grids: click to paint tiles), Raise / Lower terrain (outdoor: hold and drag; Shift
// does the opposite, the wheel sizes the brush; only the terrain is rebuilt), Block (blockout boxes
// and ramps; PgUp / PgDn lift the selected block). Under the tools: the current tool's options,
// then the actions for the selection. The status bar says what the mouse will do. Ctrl+Z / Ctrl+Y undo.
//
// Two faces: the level design tool (dangine-editor) is an ImGui studio with dockable windows:
// tools, scene tree, properties, the 3D view (the game's frame) and Top / Front / Side ortho views:
// wireframe drawings of walls, blocks, terrain and entities made from the level data, where you
// select, drag, place and paint. In game, Tab is Quick Edit: the game paused under a menu bar, the
// whole window still the scene, and whatever windows the game's QuickEdit lays out (below). In the
// 3D view the right button held looks around (WASD flies), left uses the tool where the cursor
// points, and the gizmo on the selection (overlay geometry; Q cycles move / rotate / scale) drags it.
#include <dangine/prefab_look.h>
#include <dangine/editor/cad_geometry.h>
#include <dangine/editor/editor_tools.h>
#include <dangine/editor/editor_view.h>
#include <dangine/components.h>
#include <dangine/editor/entity_props.h>
#include <dangine/scene.h>
#include <dangine/editor/bench_inspector.h>
#include <dangine/scene_tree.h>
#include <dangine/editor/level_files.h>
#include <dangine/environment.h>
#include <dangine/vector_canvas.h>

#include <dangine/dangine.h>

namespace dangine { class Thumbnails; struct TypeInfo; struct FieldInfo; struct Tweak; }
#include <imgui.h>
#include <nlohmann/json.hpp>

#include <array>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <optional>
#include <utility>
#include <string>
#include <string_view>
#include <vector>

namespace dangine {

// Editor settings (editor_settings.cpp): the ed_* cvars, and dangine-editor's own settings file.
// One option of the Editor settings window: a cvar, its label, widget and help.
struct EditorSetting {
    const char* cvar;
    const char* label;
    enum class Kind { Toggle, Float, Int, Choice } kind;
    float lo = 0.0f, hi = 1.0f;
    const char* format = "%.2f";
    const char* help = "";
    const char* choices = ""; // Choice: the labels, '\0' separated, ending in "\0\0"
    bool game = false;        // a game's option (addEditorSetting, ...ViewControl, ...ToolControl): drawn in the game colour
};
void registerEditorSettings();
// The game's options in the Editor settings window ("Editor", "Quick Edit", "Display" or a new
// category), after the editor's own. Before loadEditorSettings.
void addEditorSetting(const char* category, const EditorSetting& setting);
// A game cvar that takes another value while editing (the sandbox: god mode, frozen monsters):
// `editCvar` (registered here, "1" or "0" by `on`) holds it and shows under Edit mode as a toggle;
// the game's own value comes back when editing ends.
void addEditModeOverride(const char* cvar, const char* editCvar, bool on, const char* label, const char* help);
// The quick edit window's View controls (a game's: the pixel camera's zoom and density); live cvars,
// not saved with the editor's settings.
void addEditorViewControl(const EditorSetting& setting);
const std::vector<EditorSetting>& editorViewControls();
// The game's tool controls: under "Game tools" in the Tools section (the studio and the edit mode
// panel), below the tool's own options. Live cvars, not saved.
void addEditorToolControl(const EditorSetting& setting);
const std::vector<EditorSetting>& editorToolControls();
// The text colour of a game's own options (warm amber), so they read apart from the editor's.
ImVec4 editorGameColour();
// One setting's widget (label, slider / checkbox / radio buttons); true when it changed the cvar.
bool editorSettingWidget(const EditorSetting& setting);
// What the game's simulation is doing, shown as a small square (green, yellow, red) in the studio's
// menu bar and the quick edit window (watch ed_sim: 0 stopped, 1 paused, 2 running).
enum class SimState { Stopped, Paused, Running };
const char* simStateName(SimState state);
void loadEditorSettings(bool editorKeysOnly); // the game: only the ed_* keys
void saveEditorSettings(bool editorKeysOnly);
nlohmann::json editorSettingsEntry(const char* key);                      // one entry of editor_settings.json (null: none)
void setEditorSettingsEntry(const char* key, const nlohmann::json& value); // the rest of the file kept
int editorTheme(); // ed_theme: 0 dark, 1 light
const std::vector<std::pair<std::string, std::string>>& editModeOverrides(); // (game cvar, edit cvar) pairs
std::vector<EditorSetting> editModeSettings(); // the Edit mode category's options (the in-game window's checkboxes)

class Editor;

// The game's part in the editor.
struct EditorHooks {
    // A game's placement grid (cell size in metres, 0: none): the Place tool's ghost (editor_ghost.cpp)
    // puts the game's prefabs with a footprint on a cell's centre, and a nudge moves one cell.
    float entityGrid = 0.0f;
    glm::vec2 entityGridOrigin{0.0f}; // a corner of a cell (the map's corner)
    // A game prefab's footprint on that grid: cells across its square (0: placed freely, at the
    // editor's snap, no occupancy) and whether its ground must be flat. The ghost is red where a
    // footprint cell is taken by another placed entity's footprint, or the ground is not flat.
    // The engine's own prefabs (lights, primitives) are always placed freely.
    struct Footprint {
        int cells = 0;
        bool flat = false;
    };
    std::function<Footprint(std::string_view prefab)> footprint;
    // How the ortho views mark an entity (lights the editor tells apart itself).
    enum class Mark { Plain, Monster, Pickup };
    std::function<Mark(const Registry&, EntityId)> mark;
    // A panel under an entity's params (the sandbox: a chest's loot table); true when it changed the
    // entry. The keys it edits are left out of the params list.
    std::function<bool(nlohmann::ordered_json& entry, const EditContext& scene)> properties;
    std::vector<std::string> propertyKeys;
    // The mouse in the 3D view, each frame it is shown (studio and edit mode): the world ray under
    // the cursor, or null when the cursor is off the view (or looking). The game picks with it.
    struct Ray {
        glm::vec3 origin, dir;
        std::optional<glm::vec3> hit; // where the editor's ray meets the level (none: it hits nothing)
    };
    std::function<void(Scene&, const Ray*)> pointer;
    // Drawing while editing, with the editor's camera (debug_draw.h, Renderer overlay meshes).
    std::function<void(Scene&, Renderer&)> draw;
    // Drawing while editing and in play alike, before draw: the views Quick Edit turns on stay on
    // when the game runs (the frame's camera: the editor's while editing, the game's in play).
    std::function<void(Scene&, Renderer&)> overlay;
    // ImGui in the game's tool panel (Editor::gameToolControls), after the game's tool controls.
    std::function<void(Editor&)> tools;
    // A game's modes (editor_state.cpp): tools switched on and off, one state of the editor's state
    // machine each (Editor::toMode). While one is the state it alone gets the mouse in the 3D view
    // (nothing is picked or placed) and draws its ghost; Escape, another state or its own switch ends it.
    struct Mode {
        std::string id, label;
        std::function<void(Scene&, const Ray*)> pointer; // the mouse while it is the state (null: off the view)
        std::function<void(Scene&, Renderer&)> draw;     // its ghost, while it is the state
        std::function<void()> enter, exit;               // it became the state / stopped being it
    };
    std::vector<Mode> modes;
};

class Editor;

// Quick Edit (Tab in the game): a customisable space of floating panels over the scene, which keeps
// the whole window. The bar: Quick Edit (Save, Data tables, Controls, Exit) and Settings, a click
// that opens its settings window (settings_dialog.h): View, a tick box each for which panels show,
// and Quick Edit, the edit-mode options. The editor's panels: Tools, Selection, Camera; the game's (its
// `panels`) in the game colour. The ticks and the game's view controls' values are kept in
// editor_settings.json, and the values hold in play (a view turned on stays on). Panels float and
// may be docked to each other (game_layout.ini). Nothing of the studio's layout carries over.
struct QuickEditPanel {
    std::string id;    // saved with the ticks (kept apart from the editor's: "game_" in front)
    std::string title; // its window's title
    std::function<void(Editor&)> draw; // its contents (Editor::viewControls, gameToolControls, the game's own)
};
// A panel of the studio only (not Quick Edit): floating at first (dock it anywhere: the layout keeps
// it), hidden until ticked in the View menu or Settings > View, its tick saved with the others. The
// editor's own (Lighting) and the game's (EditorLayer::studioPanels).
struct StudioPanel {
    std::string id;    // saved with the ticks
    std::string title; // its window's title and its View menu item
    std::function<void(Editor&)> draw;
};
struct QuickEdit {
    bool camera = false;  // the editor's camera drives the view (the game camera's free turn and pan; the fly key)
    bool picking = false; // the cursor picks in the 3D view; the gizmo, the tools and their keys act there
    std::vector<QuickEditPanel> panels; // the game's floating panels
    std::function<void(Editor&)> menus; // menus of its own on the Quick Edit bar (ImGui::BeginMenu ...)
};

class Editor {
public:
    // The built-in tools: their index in toolTable(). Tools added to the table later have no name
    // here (tool() is then a value past Block; find them by id).
    enum class Tool { Select, Place, Wall, Floor, Raise, Lower, Block };

    // The state machine (editor_state.cpp): one state at a time; Escape always goes back to Select.
    //   Select: the resting state; the cursor picks, the gizmo moves the selection.
    //   Place:  a prefab clicked in a Place panel; its ghost follows the cursor until a click in the
    //           view places one (or Escape), then Select with nothing selected.
    //   Drag:   a prefab pulled out of a Place panel with the button held; its ghost follows the
    //           cursor; letting go over the view places one, anywhere else drops it; then Select.
    //   Mode:   a tool switched on (EditorHooks::modes: a game's tile painter) until switched off,
    //           Escape or another state.
    enum class EditState { Select, Place, Drag, Mode };
    EditState editState() const { return state_; }
    bool placing() const { return state_ == EditState::Place || state_ == EditState::Drag; } // a ghost follows the cursor
    const std::string& modeId() const { return modeId_; } // "" unless in Mode
    void toSelect();
    void toPlace(int prefab, bool drag); // Place, or Drag (placed where the button is let go)
    bool toPlace(std::string_view prefab); // by name (ed_place): false if there is none
    bool toMode(std::string_view id);    // false: no such mode
    bool inMode(std::string_view id) const { return state_ == EditState::Mode && modeId_ == id; }
    void toggleMode(std::string_view id) { inMode(id) ? toSelect() : void(toMode(id)); }

    // `scene` may be null (no state runs one): the host rebinds it with setScene as the current state changes.
    explicit Editor(Scene* scene, EditorHooks hooks = {}) : scene_(scene), hooks_(std::move(hooks)) {}

    bool active() const { return active_; }
    Scene& scene() { return *scene_; } // the scene it edits (only while hasScene())
    bool hasScene() const { return scene_ != nullptr; }
    void setScene(Scene* scene) { scene_ = scene; } // the current state's scene (null: none)
    // Starts editing the current level (false, with a reason in `why`, if it cannot be edited).
    bool begin(std::string& why);
    void end();

    // A view of the frame and its camera (low-res target pixels, origin top-left).
    struct Panel {
        const char* name;
        int x, y, w, h;
        Camera camera;
    };

    void update(const Input& in, float dt);
    void draw(Renderer& r); // the frame size, and the gizmo / ghost as overlay meshes
    void drawTabViews(Renderer& r); // the studio tab's own sub-viewports (a bench, a preview, the Mockup), level or not
    void imgui();                          // windows and overlay lines (window pixels)
    // The level design tool (dangine-editor): menu bar, tool, scene tree and property panels around
    // the views. Off: Quick Edit (the game's QuickEdit says what it shows).
    void setStudio(bool on); // and the audio player's music (audio_player.h: the studio has its own), and its free rotation
    // The iso view's free rotation, one for Quick Edit (off at first) and one for the studio (on at
    // first), kept in editor_settings.json ("quick_edit"); the view takes the current mode's.
    void setFreeRotation(bool on);
    void setQuickEdit(QuickEdit quick) { quick_ = std::move(quick); }
    // The game's studio-only panels, after the editor's own (Lighting).
    void setStudioPanels(std::vector<StudioPanel> panels);
    // The open level's environment (its document's "environment" over the game's), and setting it: into
    // the document and the scene, live (relight: the entities' light too, once a control is let go).
    Environment levelEnvironment() const;
    void setLevelEnvironment(const Environment& env, bool relight);
    void worldLightingUi(); // the Lighting panel (editor_environment.cpp)
    // A studio-only panel shown (StudioPanel: hidden until ticked).
    bool floatingShown(const std::string& id) const;
    bool ownsCamera() const { return studio_ || quick_.camera; } // the editor's camera drives the view
    bool picks() const { return studio_ || quick_.picking; }     // the cursor, gizmo and tools act in the 3D view
    // Quick Edit's panels (quick_edit.cpp): their ids, and whether one is shown (Settings > View; the
    // console's ed_quick). Ids: tools, selection, camera, then the game's (game_<id>).
    std::vector<std::string> quickItems() const;
    bool quickShown(const std::string& id) const;
    void setQuickShown(const std::string& id, bool on);
    void loadQuickEdit();       // the ticks and the view controls' values (editor_settings.json); after Game::init
    void saveQuickEdit() const; // (not in scripted runs)
    // Saved view control values whose cvar did not exist yet when loaded (a game registers some with its
    // level): set once it does. Every frame, in play too (the host's imgui).
    void applyPendingViewValues();
    // Panel contents a game's panels may use: its view controls (addEditorViewControl; a change is
    // saved), its tool controls (addEditorToolControl, EditorHooks::tools) and the iso camera's free
    // rotation (nothing for another camera).
    void viewControls();
    void cameraControls();
    void gameToolControls();
    void setFromStudio(bool on) { fromStudio_ = on; } // the in-game mode inside the studio's Play (Esc goes back)
    void setSimState(SimState state) { sim_ = state; } // the host's (editor_host.cpp)
    SimState simState() const { return sim_; }
    // A gizmo handle grabbed at the crosshair: the mouse drags it, so the camera must not turn or move.
    bool holdsCamera() const { return gizmoDrag_ >= 0 && gizmoAim_; }
    // The 3D viewport's camera (editor_view.h): its mode, its view, its update.
    bool flying() const { return view_.mode() == EditorViewMode::Fly; }
    EditorView& view() { return view_; }
    const EditorView& view() const { return view_; }
    Camera viewCamera() const { return view_.camera(*scene_); }
    // The viewport's home camera mode, in game and in the studio (EditorLayer::view / studioView).
    void setViewHomes(EditorViewMode inGame, EditorViewMode studio) { homeGame_ = inGame, homeStudio_ = studio; }
    // The viewport looks through a camera the cursor picks with and drags pan: the studio's iso camera,
    // or the game's own (Tab over a camera entity).
    bool isoView() const { return view_.mode() == EditorViewMode::Iso || view_.gameView(*scene_); }
    // Each frame but walking (the host updates the player then): `keys` fly or pan.
    void updateView(Input& in, float dt, bool keys);
    // The player start (the level's "start" spawn): Play begins there, never at the camera.
    std::optional<SpawnPoint> playerStart() const;
    bool setPlayerStart(const glm::vec3& at, float yawDeg); // in the document; false (status_ says why) if not open ground
    const std::string& status() const { return status_; }
    // Console forms of the shape tools (edit height c r delta [ceiling] | slope c0 r0 c1 r1 [rise] |
    // chamfer c r nw|ne|se|sw): "height", "slope" (call twice: start, end), "chamfer:<corner>".
    void shapeCommand(const std::string& what, glm::ivec2 tile, float value, bool ceiling = false);
    // Storeys (rooms over rooms, grid_map.h): Wall, Floor and the shape tools work on the active
    // storey's plan. 0 is the top-level grid; addStorey puts a new one over the highest (1 m of rock
    // between) and makes it active.
    int storey() const { return storey_; }
    int storeyCount() const;
    bool setStorey(int storey);
    bool addStorey(float height = 0.0f); // 0: the level's wallHeight
    // The studio's 3D view clicked into: the mouse is captured (look, WASD, the crosshair aims).
    bool aiming3D() const { return aim3D_; }
    bool looking() const { return looking_; }     // right click held: the mouse looks, WASD fly
    bool studio() const { return studio_; }
    int keyCapture() const { return bindCapture_; }
    bool viewFocused() const { return focus3D_; } // the studio's 3D view was clicked: its keys (Enter: full window)
    // Editor controls: waiting for a key to bind (Esc cancels it, not the game's menu).
    bool capturingKey() const { return bindCapture_ >= 0; }
    void cancelKeyCapture() { bindCapture_ = -1; }
    // ed_right_click: in the in-game edit mode, right click is held to look (else it toggles the cursor).
    static bool rightClickHolds();
    bool aimsAtHandle() const { return gizmoHover_ >= 0; }
    int gizmoHover() const { return gizmoHover_; }
    int gizmoDragged() const { return gizmoDrag_; }
    glm::vec4 selectionPos(); // x, y (a block's base, an entity's world y), z, yaw
    // The studio with its 3D view not focused (no look, no drag), or the window itself in the
    // background: the world is paused and the engine idles between frames (main.cpp), so the
    // editor costs next to nothing while you work in its panels or another program.
    bool paused() const;
    const nlohmann::ordered_json* selectedEntry() { return item(); } // the selection's level entry, or null
    float selectionScale() { const auto* it = item(); return it && !blockSel_ ? entryScaleOf(*it).x : 0.0f; } // x, y, z and yaw of the selected entry (zeros: none)
    void setThumbnails(const Thumbnails* thumbs) { thumbs_ = thumbs; } // the Place palette's pictures
    // The Place panels (editor_place.cpp): a filter and a thumbnail palette of the engine's prefabs
    // (`engine`: lights, primitives; the editor's Place panel) or the game's (the rest; a game's own
    // place panel calls it), in their folders. A click picks the prefab and the Place tool; a click in
    // the view then places it (snapped: the game's entity grid, else Snap).
    void placePalette(bool engine);
    // A value copied into every entity placed from now on whose prefab reads that param ("team" =
    // "1"), so a run of buildings goes down for one side; "" clears it. Not saved.
    void setPlacePreset(const std::string& param, const std::string& value);
    std::string placePreset(const std::string& param) const;
    ScreenRect sceneArea() const; // where the 3D view goes (empty: the whole window; always in Quick Edit)
    float paintMs() const { return lastPaintMs_; } // Blend2D drawing last frame
    int paints() const { return lastPaints_; }
    std::uint64_t treeBuilds() const { return treeBuilds_; } // the scene tree's rebuilds so far (it keeps its rows until the scene changes)
    // The studio's 3D view has the keyboard (clicked into): WASD flies. Always in game.
    // WASD fly the camera: in game always, in the studio while right click is held in the 3D view
    // (not while nudging or dragging a handle).
    bool cameraKeys() const { return (!studio_ || looking_ || aim3D_) && !nudging_ && !holdsCamera(); }
    void restore() { reload(); }              // rebuild from the document (after playing)
    bool showsFrame() const { return (active_ && studio_) || shell_; } // the frame is shown in the 3D window, not blitted
    // The studio's shell while the game's first level loads (the studio executable): its bars, its
    // panels in their places saying so, and the 3D view showing the frame (the loading screen there).
    // Nothing of the level is touched. Off when the studio begins on the loaded level.
    void setShell(bool on, Renderer* r = nullptr);
    bool shell() const { return shell_; }
    // The shell with no game (the studio boots to it, File > Close level comes back to it): the 3D view
    // is the level picker (level_picker.cpp) and File opens levels; off while a picked level loads.
    void setPicker(bool on);
    // The running game's frame in the current ImGui window at `size` (from the cursor): the frame is made
    // at that size (sceneArea), and the engine renders the game only while a tab shows it (gameShown).
    // False when there is nothing to show yet. The Level tab's 3D view, and any tab's (studioGameView).
    bool gameFrame(const ImVec2& size);
    // A tab showed the game's frame in the last ImGui pass: read by the next frame's render (which comes
    // before that frame's ImGui), so the game renders on the very next frame after a tab shows it.
    bool gameShown() const { return gameShown_; }
    // A tab's game view plays (studioGameView's Play): the game runs in that panel with its own view and
    // takes the keys while the panel has them. The editor host hands the player its agent meanwhile.
    bool gamePlaying() const { return gamePlaying_; }
    void setGamePlaying(bool on) { gamePlaying_ = on, gameFocused_ = on && gameFocused_; }
    bool gameFocused() const { return gamePlaying_ && gameFocused_; } // the playing panel has the keys
    bool gameHud() const { return gameHud_; } // the game's HUD in a tab's view (StudioGame::hud)
    // One of the game's Quick Edit panels' contents, by id, drawn in the current window (studioGamePanel).
    bool drawGamePanel(std::string_view id) {
        for (const QuickEditPanel& p : quick_.panels)
            if (p.id == id) return p.draw(*this), true;
        return false;
    }
    void setGameHud(bool on) { gameHud_ = on; }
    void setGameFocused(bool on) { gameFocused_ = on; }
    bool picker() const { return shell_ && picker_; }
    // File > Close level: the game goes (the host stops it), the shell's picker again.
    bool takeCloseLevel() { return std::exchange(closeLevel_, false); }
    void requestCloseLevel() { closeLevel_ = true; } // as File > Close level, without asking
    // A tab's game on its button (StudioGame::onButton): the tab asks, the host starts it.
    void requestTabGame() { tabGame_ = true; }
    bool takeTabGame() { return std::exchange(tabGame_, false); }
    // The tab whose game runs (or starts) now; empty: the Level tab's, or none (the host keeps it).
    void setTabGameOwner(std::string tab) { tabGameOwner_ = std::move(tab); }
    const std::string& tabGameOwner() const { return tabGameOwner_; }
    // Requests from the menus, taken by the game: open a level, play from the camera.
    std::string takeOpenLevel() { return std::exchange(openLevel_, std::string()); }
    // File > New level: writes a level of the game's format (newLevelDocument, levels.h) with this
    // metadata, and asks for it to open; false (status set) if the file could not be written.
    bool newLevel(const std::string& name, const nlohmann::ordered_json& meta);
    bool takePlay() { return std::exchange(playRequested_, false); }
    bool takeFullWindow() { return std::exchange(fullWindowRequested_, false); } // Play > Edit in the full window (as Enter)

    // The edits (keys, clicks, panel and console commands all come here).
    void setTool(Tool t) { tool_ = t; }
    Tool tool() const { return tool_; }
    // The tool and action tables (editor_tools.cpp), and what applies now.
    static const std::vector<EditorTool>& toolTable();
    static const std::vector<EditorAction>& actionTable();
    const EditorTool& currentTool() const;
    bool setTool(std::string_view id, std::string* why = nullptr); // false (why) if unknown or not for this level
    unsigned levelKind() const;      // edtool::Grid / Terrain bits (0: neither)
    // The opt-in modules on (edmod bits; all by default). Tools, actions, views and windows of the
    // others are not shown, and their console verbs refuse.
    void setModules(unsigned modules) { modules_ = modules; }
    unsigned modules() const { return modules_; }
    bool has(unsigned module) const { return module == 0 || (modules_ & module) == module; }
    unsigned selectionKind() const;  // edtool::Nothing / Entity / Block
    std::vector<int> visibleTools() const; // indices into toolTable(), in panel order: key 1 is the first
    bool toolUsable(int index) const;      // shown and its selection need is met
    bool actionShown(int index) const;     // an actionTable() entry, for the selection
    std::string toolsText() const;         // the console's ed_tools: tools, keys, actions
    unsigned underCursor(std::string* label = nullptr) const; // edtool::Target under the 3D cursor / crosshair
    bool select(int index);      // an entry of the document's "entities" (-1: none)
    bool selectEntity(EntityId e); // any live entity: a level one as its entry, a spawned one in the scene tree (ed_select)
    bool selectBlock(int index); // an entry of "blocks"
    bool blockSelected() const { return blockSel_ && selected_ >= 0; }
    int blockCount() const;
    void placeBlock(glm::vec3 base, float yawDeg); // the panel's shape and size
    void raise(float dy);                          // a block, up or down
    int selected() const { return selected_; }
    EntityId treeEntity() const { return treeEntity_; } // a spawned entity picked in the scene tree, else none
    const std::string& treeLayer() const { return treeLayer_; } // a layer picked in the scene tree, else ""
    void nudge(glm::vec2 deltaXZ);
    void parentSelection(int parent) { setParent(selected_, parent); } // -1: none; keeps its place
    void rotate(float degrees);
    void remove();
    void duplicate();
    bool place(const std::string& prefab, glm::vec3 at, float yawDeg); // at: where it stands (x, z snapped)
    // The Place tool's ghost (editor_ghost.cpp): where `prefab` would go for a point on the level,
    // world aligned at placeYaw_, which only Rotate left turns.
    struct PlaceSpot {
        glm::vec3 at{0.0f}; // where it stands: a cell's centre on a game's grid, else the editor's snap
        int cells = 0;      // its footprint (0: free placement)
        bool ok = true;     // its cells free and its ground flat as needed
        const char* why = "";
    };
    EditorHooks::Footprint footprintOf(std::string_view prefab) const;
    PlaceSpot placeSpot(const std::string& prefab, glm::vec3 point) const;
    bool placeCellFree(glm::vec2 centre) const; // no placed entity's footprint over that grid cell
    void placeAtSpot(glm::vec3 point);           // the Place tool's click: the ghost's spot, if it may go there
    void rotateLeft(bool back);                  // Rotate left (bind_rotate_left): the ghost, else the selection
    float rotateStep() const;                    // ed_place_step (Editor settings), at least 1 degree
    float placeYaw() const { return placeYaw_; }
    int ghostDrawn() const { return ghostDrawn_; }
    std::string cursorText() const; // ed_cursor: the 3D view's cursor ray, what it hits, the state and the ghost
    // Placing is one at a time: a thumbnail clicked (then a click in the view) or dragged into the
    // view (let go there) places one, and the editor is back in Select with nothing selected.
    bool cancelState();              // Escape: back to Select; false when already there
    void endPlaceDrag();             // each frame: a thumbnail dragged and let go over the view places it
    float floorAt(glm::vec2 xz) const; // the floor there: a dungeon's storey, else the first collision straight down, else the terrain, else 0
    bool paint(glm::ivec2 tile, bool wall); // world tile; floor on or past the edge grows the grid
    // Enlarges the level: dungeon grids by `amount` wall tiles on every side (or one: n/s/e/w);
    // outdoor terrain by `amount` metres east and south (its heightfield starts at 0, 0).
    bool grow(int amount, char side = 0);
    std::string bounds() const; // the level's extent, as text
    void sculpt(glm::vec2 xz, float height);
    void undo();
    void redo();
    // Writes the document to assets/maps/<name>.json (both trees); name "" = the current level. Saving
    // merges the unsaved entities into the file (editor_unsaved.cpp).
    bool save(const std::string& name, std::string& message);

    // Unsaved entities (editor_unsaved.cpp): the level's entities not as the file has them. Each entry
    // carries a runtime id ("_id", never written), and the editor keeps the level as last opened or
    // saved; the difference is the list. They live in the scene all along (placed, moved, edited
    // live, nothing reloads); the scene tree shows them in italics with a *, the 3D view a * above
    // them (the debug layer). Save merges them into the file; Revert drops them (the file's level).
    struct Unsaved {
        std::vector<int> added;   // entries (indices) not in the file
        std::vector<int> changed; // entries the file has otherwise
        std::vector<std::string> removed; // the types of the file's entries deleted since
        bool any() const { return !added.empty() || !changed.empty() || !removed.empty(); }
    };
    const Unsaved& unsaved() const;
    bool entryUnsaved(int index) const;    // added or changed
    bool entityUnsaved(EntityId e) const;  // a placed entity whose entry is
    void revertLevel();                    // the file's level again: the unsaved entities dropped
    bool dirty() const { return dirty_; }
    bool helpOpen() const { return helpOpen_; } // F1 help window
    int entityCount() const;
    void flush(); // rebuild now if an edit is waiting
    // The tweaks (tweaks.h): baking each into its home (editor_tweaks.cpp), console tweaks_bake.
    bool bakeTweak(const Tweak& t, std::string& message);
    int bakeAllTweaks(std::string& message);
    void registerTweakBakeCommands();

    // What the view ray hits: a floor or terrain point, or a grid wall (its tile).
    using Hit = EditorHit;
    std::optional<Hit> castRay(const glm::vec3& origin, const glm::vec3& dir, float maxDist = 1.0e4f) const;
    // The picker: the first entity along the ray (probe.h pickEntity: one box per root entity, its
    // children with it), not past the level's surface. Any entity, placed or spawned.
    EntityId pickAny(const glm::vec3& origin, const glm::vec3& dir) const;
    EntityId pickAlong(const glm::vec3& origin, const glm::vec3& dir, const std::optional<Hit>& level) const; // with the ray's hit known
    int pickEntity(const glm::vec3& origin, const glm::vec3& dir) const; // pickAny's document index, -1 none (or a spawned entity)
    std::string pickTip(EntityId e) const; // what the picker found: its name, kind, id, level entry or spawned, components, box
    EntityId hoverEntity() const { return hoverEntity_; } // what the cursor is on in the 3D view (Select), else none
    // Where the ray under the cursor in the 3D view meets the level (nothing when the cursor is off the view).
    std::optional<glm::vec3> cursorPoint() const { return cursorHit_ ? std::optional<glm::vec3>(cursorHit_->point) : std::nullopt; }
    int pickBlock(const glm::vec3& origin, const glm::vec3& dir, float* distance = nullptr, glm::vec3* normal = nullptr) const;

private:
    // An ortho view: the level drawn as lines, looking along one axis. Screen = centre of the
    // view + (p.u - centre.x, p.v - centre.y) * scale.
    struct OrthoView {
        const char* name;
        glm::vec3 u, v;
        glm::vec2 centre{0.0f};
        float scale = 16.0f; // pixels per metre
        bool touched = false;     // zoomed, panned or framed: stop fitting the level
        glm::vec2 fitSize{0.0f};  // the size the level was last fitted to
        VectorCanvas canvas;
        int hover = -1; // the gizmo handle under the cursor (editor_ortho.cpp)
        // What the canvas last showed: redrawn only when this changes.
        struct Stamp {
            int w = 0, h = 0;
            glm::vec2 centre{0.0f};
            float scale = 0.0f;
            std::uint64_t revision = 0;
            int selected = -1;
            bool blockSel = false;
            glm::vec3 camRest{0.0f}, camFwd{0.0f};
            int gizmo = -1, hover = -1, drag = -1; // gizmo mode (-1: hidden), handles hovered and dragged
            int theme = 0;                         // ed_theme: the colours
            bool areas = false;                    // ed_areas: the areas drawn
            bool operator==(const Stamp&) const = default;
        } last;
    };
    void studioUi();
    // The 3D view's blockout chip and gizmo (editor_gizmo.cpp).
    enum class Gizmo { Move, Rotate, Scale };
    void blockoutUi();
    void settingsUi();
    // The studio's Settings > Editor controls and Game controls (editor_settings.cpp).
    void bindingsTable(bool editorKeys);
    void editorControlsPage();
    void gameControlsPage();
    glm::vec3 gizmoAnchor();
    glm::vec3 gizmoAxis(int axis);
    bool gizmoShown();
    float gizmoLength(const Camera& cam);
    bool gizmoAxisOn(int axis);                      // every axis, for blocks and entities alike
    glm::vec3 gizmoRingAxis(int ring);               // what ring 0 (pitch), 1 (yaw), 2 (roll) turns about: yaw, then local x, then local z
    bool gizmoRingOn(int) const { return true; } // pitch, yaw and roll: every ring, always
    void scaleEntityBy(int axis, float metres, bool fine); // an entity's scale on its own axis (-1: all): scaleStart_ * (1 + metres)
    void setScale(glm::vec3 s);                    // an entity's scale, live; dragging: one undo step per drag
    void setAngle(const char* key, float degrees); // "pitch", "yaw" or "roll" of the selection, live; one undo step per drag
    static glm::vec3 entryScaleOf(const nlohmann::ordered_json& e);
    int gizmoPick(const glm::vec3& origin, const glm::vec3& dir); // the handle a ray points at (-1 none)
    void gizmoBegin(const glm::vec3& origin, const glm::vec3& dir, int handle);
    void gizmoUpdate(const glm::vec3& origin, const glm::vec3& dir);
    void drawGizmo(Renderer& r);
    glm::vec3 chipTarget(const Panel& p, glm::vec2 mouse);
    void drawChipGhost(Renderer& r);
    void view3D(ImVec2 min, ImVec2 size, bool hovered);
    void orthoView(OrthoView& v);
    void paintOrtho(OrthoView& v, int w, int h, float pixelScale); // the drawing (editor_ortho.cpp)
    // The ortho views' 2D gizmo on the selection (editor_ortho.cpp): move arrows, the yaw ring (Top)
    // and scale handles. Handles are in view pixels about the anchor.
    int orthoGizmoMode(const OrthoView& v);      // the gizmo shown in this view (-1: none)
    glm::vec3 orthoAnchor();
    // An entity's box in world space (corner i: bit 0 max x, bit 1 max y, bit 2 max z, before yaw),
    // from its model, rig, sprite or body (else its collider); false if it has none.
    bool entityBox(EntityId e, std::array<glm::vec3, 8>& corners) const;
    int orthoGizmoPick(const OrthoView& v, glm::vec2 mouse); // mouse: pixels from the view's centre
    int orthoScaleAxis(const OrthoView& v, int handle);      // the block size index a scale handle changes
    bool orthoGizmo(OrthoView& v, ImVec2 mid, bool hovered); // hover / drag; true: it has the mouse
    void drawOrthoGizmo(BLContext& c, const OrthoView& v, double mx, double my, double k);
    // View > Areas (editor_areas.cpp, area_view.h): the area outlines and portals in an ortho view
    // (`px`: world to canvas pixels; ids at the areas' centres in Top), and the area at a point for
    // the status bar ("" while the view is off or the level has none; `column`: the tile's area,
    // whatever the height).
    void paintAreas(BLContext& c, const OrthoView& v, const std::function<BLPoint(const glm::vec3&)>& px, double k);
    std::string areaHover(const glm::vec3& point, bool column) const;
    void ensureGeometry();      // wall and terrain lines for the level as built
    void trackCamera(float dt); // where the camera came to rest
    static std::vector<std::pair<glm::vec3, glm::vec3>> blockEdges(const nlohmann::ordered_json& b);
    void toolsUi();       // the tool list, the mode bar and the selection's actions (editor_tools.cpp)
    std::string mouseLine() const; // the current tool's hint, and what the cursor is on
    void terrainBrushUi(); // Raise / Lower options
    // Shaping grid tiles (editor_vertical.cpp): Height, Slope and Chamfer tools.
    bool shapeReady(glm::ivec2 tile);                // a grid level and an open tile (else status_ says why)
    nlohmann::ordered_json& tileEntry(glm::ivec2 tile); // this tile's own entry in "tiles" (merged, last)
    void setTileCorners(glm::ivec2 tile, bool ceiling, const std::array<float, 4>& absolute); // world heights
    void liftTile(glm::ivec2 tile, float delta);     // floor (or ceiling, shapeCeiling_) up / down
    void slopeClick(glm::ivec2 tile);                // first click: start; second: slope the run
    void chamferAt(glm::ivec2 tile, const glm::vec3& point); // the corner nearest `point`: half, full, none
    void shapeUi(int which);                         // mode bar: 0 Height, 1 Slope
    void storeyUi();
    // Hints (editor_tools.cpp): F1 opens a help window (the current tool's controls, every tool for
    // this level, the selection's actions and their keys). The right button only looks or pans: no menu.
    void helpUi();
    bool helpOpen_ = false;
    float lookHeld_ = 0.0f; // seconds the right button has been down in the 3D view                                 // the storey picker (grid tools' options)
    nlohmann::ordered_json& plan();                  // the active storey's object ("grid", "gridOrigin", "tiles")
    float planBase() const;                          // the active storey's floor height (world y)
    int storey_ = 0;
    bool shapeCeiling_ = false;
    float shapeStep_ = 0.5f, slopeRise_ = -0.5f;
    bool slopeCeiling_ = true;
    std::optional<glm::ivec2> slopeStart_;
    void placeUi();        // Place: the prefab palette
    bool toolDrags() const; // the current tool repeats along a held drag
    float sculptHeight() const; // Raise / Lower: metres per stroke, signed (Shift flips)
    void useTool(Hit hit);      // a table tool's `use`
    void wheelBrush(float notches);
    void selectionUi();
    void toolListUi();         // toolsUi's parts: the tools and the current one's options,
    void gameToolsUi();        // the game's tool controls (in its colour),
    void selectionActionsUi(); // the selection's actions
    void sceneTreeUi(); // the Scene tree panel (editor_scene_tree.cpp)
    void spawnedUi();   // Properties for a spawned entity picked in the tree
    void layerUi();     // Properties for a layer picked in the tree
    // The components an entity carries (Properties): a section per reflected one. `scene` is the level's, or a
    // bench's with `bench` set: then an edit changes that copy alone (bench_inspector.h).
    void componentsUi(Scene& scene, EntityId e, BenchInspector* bench = nullptr);
    friend void studioComponentsUi(Scene& bench, EntityId e, BenchInspector& inspector);
    void tweaksPanel(); // the Tables tab's Tweaks panel
    bool bakeEntityTweak(const Tweak& t, std::string& message);
    void componentFieldsUi(Scene& scene, EntityId e, const TypeInfo& type, BenchInspector* bench);
    void fieldScopeMenu(Scene& scene, EntityId e, const TypeInfo& type, const FieldInfo& field); // right click: keep for / revert
    void benchFieldMenu(Scene& bench, EntityId e, const TypeInfo& type, const FieldInfo& field, BenchInspector& inspector); // the same on a bench
    void commitTweak(); // an inspector edit, once its control is let go, becomes a tweak (tweaks.h)
    void saveAsPopup();
    static bool writeLevel(const std::string& name, const nlohmann::ordered_json& doc); // both asset trees
    std::string hoverText() const;
    // The document's blocks as raycastBlocks reads them, converted once per revision (not per cast).
    mutable nlohmann::json blocksJson_;
    mutable std::uint64_t blocksFor_ = 0;
    const nlohmann::json& blocksJson() const;
    void act(const glm::vec3& origin, const glm::vec3& dir); // the tool, along a ray
    void actAt(glm::vec3 point);                           // the tool, at a point of the Top view
    void setBlockY(float y);
    glm::vec3 focus() const;   // the selection's position (else the camera's feet)
    void moveTo(glm::vec3 p); // setPos, recorded: one undo step per drag
    void rotationField(nlohmann::ordered_json& it); // Properties: Rotation X / Y / Z (pitch, yaw, roll)
    // The selection's world position, X, Y and Z alike: its document "pos" (local under a parent) and on
    // screen at once, no level rebuild; free (a game's grid is for placing only).
    void setPos(glm::vec3 p);
    glm::vec3 selectionAt() const; // the selection's world position (an entity's, a block's base)
    void moveToGround();         // an entity's bottom onto the floor under it (Properties)
    void snapXZ(float step);     // an entity's x and z to the nearest multiple of `step` (Properties)
    float groundUnder(EntityId e, glm::vec2 xz, float top) const; // the floor below `top`, past the entity's own colliders
    void upgradeFormat(nlohmann::ordered_json& doc) const; // an older level file to format 2 (level_pos.h)
    void edit(bool rebuild = true); // record the document before a change (undo), and mark the rebuild
    void changed();                 // after changing the selection: blocks rebuild now, entities soon
    nlohmann::ordered_json* item(); // the selected entity or block entry
    void reload(); // rebuild the level from the document, keeping the camera
    EntityId entityFor(int index) const;
    nlohmann::ordered_json* entry(int index);
    glm::vec2 entryPos(const nlohmann::ordered_json& e) const; // x and z, world (a child's from its parents)
    float entryHeight(int index) const;                        // y, world (a child's from its parents)
    // Parents in the document ("parent": index; the child's pos and yaw local to it).
    struct DocPose { glm::vec2 xz{0.0f}; float yawDeg = 0.0f; float y = 0.0f; };
    DocPose docPose(int index, int depth = 0) const; // world, from the document's parent chain
    int parentIndex(int index) const;                // -1: none
    bool descends(int index, int ancestor) const;    // index is ancestor or under it
    void setParent(int index, int parent);           // keeps its place in the world
    int indexOf(const nlohmann::ordered_json& e) const; // an entity entry's index, -1 if not one
    void parentField();                // the selection's Parent combo (Properties)
    void unparentRemoved(int removed); // before entry `removed` goes: indices and orphans fixed
    std::string prefabName() const;
    void spawnEntry(int index); // a new document entry spawned on its own (no level reload)
    void syncIds();             // every entity entry its own "_id" (new ones, copies)
    void snapshotSaved();       // the document as the file now has it (opened, saved)
    nlohmann::ordered_json fileDoc() const; // the document as written: no "_level", no "_id"
    void reapplyEntry(int index);           // the entry's params onto its live entity (no respawn)
    void removeLive(int index);             // the entry's entity gone from the scene, the others renumbered
    void drawUnsavedMarks();                // a * over each unsaved entity (the debug layer)
    nlohmann::ordered_json saved_;          // snapshotSaved
    int nextEntryId_ = 1;
    mutable Unsaved unsaved_;
    mutable std::uint64_t unsavedFor_ = 0;

    Scene* scene_ = nullptr;
    EditorHooks hooks_;
    bool active_ = false;
    bool wasNoclip_ = false;
    Tool tool_ = Tool::Select;
    nlohmann::ordered_json doc_;
    std::string savedAs_;      // file name to save to ("" until chosen, for generated levels)
    std::vector<std::string> undo_, redo_;
    bool dirty_ = false;       // differs from the file on disk
    float rebuildIn_ = -1.0f;  // seconds until the pending rebuild (< 0: none)
    int selected_ = -1;
    int prefab_ = 0;           // index into scene_->prefabs.list()
    float snap_ = 0.25f;       // metres, for nudges and placement
    glm::vec2 entityOnGrid(glm::vec2 xz) const; // the game's entity grid (EditorHooks::entityGrid), else as is
    float brush_ = 4.0f;       // terrain brush radius
    float strength_ = 1.0f;    // terrain: metres raised or lowered per stroke
    glm::vec3 cursorO_{0.0f}, cursorD_{0.0f}; // the ray under the cursor in the 3D view (cursorRay_: valid)
    bool cursorRay_ = false;
    std::optional<EditorHit> cursorHit_; // what that ray hits: the editor's one cast of it a frame
    std::string status_;       // last message, shown in the status bar
    std::string hover_, hoverShown_; // world coordinates under the cursor in an ortho view (this frame, last frame)
    char saveName_[64] = {};
    bool studio_ = false;
    bool freeRotationIn_[2] = {false, true}; // Quick Edit's, the studio's
    bool zoomExtents_ = true; // "Zoom extents while focusing": a tree pick also zooms to the entity (both faces)
    unsigned modules_ = edmod::All;
    bool layoutBuilt_ = false;
    bool layoutChecked_ = false; // first studio frame: a layout from editor_layout.ini counts as built
    bool showOrtho_ = true;    // the three ortho views beside the 3D view
    std::string maximized_;    // the view (Top, Front, Side, 3D) filling the middle, "" none
    float barHeight_ = 0.0f;   // the studio's menu / status / hint bars, measured inside one last frame
    void viewTitleBar(const char* view); // the view's title bar: its name, Maximise / Restore, double click
    void setMaximized(const std::string& view); // "" restores (the splits as they were before)
    std::vector<std::pair<unsigned, ImVec2>> splitSizes_; // dock nodes' sizes when a view was maximised
    bool restoreSplits_ = false;
    bool frameViews_ = false;  // centre the ortho views on the selection this frame
    ScreenRect area_; // the 3D window's content (framebuffer pixels)
    char prefabFilter_[32] = {};
    char placeFilter_[2][32] = {}; // the Place panels' filters: [0] the game's, [1] the engine's
    std::map<std::string, std::string> placePresets_; // setPlacePreset
    char treeFilter_[32] = {};
    std::pair<int, bool> treeShown_{-1, false}; // the selection the scene tree last drew (opens its folders when it changes)
    EntityId treeShownEntity_ = kNoEntity;
    std::vector<SceneTreeNode> treeNodes_; // the scene tree's rows, rebuilt when the registry's structure moves (or an eye is clicked)
    std::uint64_t treeNodesStructure_ = 0;
    const Scene* treeNodesScene_ = nullptr;
    bool treeNodesStale_ = true;
    std::uint64_t treeBuilds_ = 0;
    EntityId treeEntity_ = kNoEntity; // a spawned entity picked in the scene tree (it has no document entry)
    EntityId hoverEntity_ = kNoEntity; // the picker's find under the cursor (Select)
    struct PendingTweak {
        EntityId e = kNoEntity;
        std::string component, field;
        nlohmann::json was; // the value before the edit
    };
    std::optional<PendingTweak> tweakPending_; // an inspector edit not let go yet
    bool tweakForKind_ = false; // new inspector tweaks: the whole kind, else this entity
    std::string tweakStatus_;   // the Tweaks panel's last message
    std::string treeLayer_;           // a layer picked in the scene tree ("" none)
    void pickInTree(EntityId e, const std::string& layer); // a spawned entity or a layer (the other cleared)
    void focusOn(EntityId e); // a tree pick: the iso view glides onto it (zoomed to its extents: zoomExtents_)
    void setZoomExtents(bool on);
    bool openSaveAs_ = false;
    bool openDialog_ = false, newDialog_ = false, infoDialog_ = false; // File > Open level, New level, Level info
    nlohmann::ordered_json newMeta_;  // New level: the metadata it was given
    RecentLevels recent_;
    EditContext props_; // the Properties panel's suggestions (filled on first use)
    const Thumbnails* thumbs_ = nullptr;
    bool playRequested_ = false;
    bool fullWindowRequested_ = false;
    std::string openLevel_;
    bool blockSel_ = false;     // selected_ is an index into "blocks", not "entities"
    int shape_ = 0;             // Block tool: 0 box, 1 ramp
    glm::vec3 blockSize_{2.0f, 1.0f, 2.0f};
    mutable glm::ivec2 target_{0};
    mutable Renderer* renderer_ = nullptr; // from the last draw, for the canvases
    std::uint64_t revision_ = 1;  // counts changes to the document (the ortho views redraw)
    std::uint64_t reloads_ = 1, geometryFor_ = 0;
    std::vector<CadSegment> geometry_; // walls and terrain as lines, for the level as last built
    glm::vec3 camLast_{0.0f}, camLastFwd_{0.0f}, camRest_{0.0f}, camRestFwd_{0.0f, 0.0f, -1.0f};
    float camStill_ = 0.0f;
    bool camRestValid_ = false;
    bool focus3D_ = false;  // the 3D view was clicked into (keys fly the camera)
    bool hover3D_ = false;  // the cursor is over the 3D view this frame
    float viewHeight_ = 720.0f; // the 3D view's height in window pixels (an iso drag pans by it)
    bool wheelTool() const { return tool_ == Tool::Raise || tool_ == Tool::Lower || chipDrag_; } // the wheel is the tool's
    bool showSettings_ = false, settingsDirty_ = false; // Settings > Editor settings
    int settingsCategory_ = 0;
    int bindCapture_ = -1;      // Settings > Editor / Game controls: the binding (bindingDefs index) waiting for a key
    bool padCapture_ = false;   // ...for its controller button (the Game controls' Controller column)
    bool rightTaken_ = false;   // in-game edit mode: this frame's right click already freed the cursor
    int rightMode_ = -1;        // in-game edit mode: the ed_right_click last applied (-1: since begin())
    bool fromStudio_ = false;
    SimState sim_ = SimState::Running;
    void simBadge() const; // the sim state's square, its words on hover
    void quickEditBar();   // Quick Edit's menu bar
    void quickEditUi();    // the bar and the shown components' windows
    void quickSettingsUi(); // Quick Edit's settings window: View (a tick box per panel), Quick Edit (the edit-mode options)
    bool showQuickSettings_ = false;
    int quickSettingsPage_ = 0;
    void quickWindow(const std::string& id, const std::string& title, ImVec2 at, ImVec2 size, bool game, const std::function<void()>& body);
    void quickTools();     // the Tools panel: the tools, the current one's options, the mouse hint
    void quickSelection(); // the Selection panel: what the cursor is on, the selection and its actions, undo / redo
    QuickEdit quick_;
    // The studio-only panels: the editor's (Lighting; kEditorStudioPanels of them), then the game's.
    static constexpr std::size_t kEditorStudioPanels = 1;
    std::vector<StudioPanel> studioPanels_{{"lighting", "Lighting", [](Editor& e) { e.worldLightingUi(); }}};
    std::map<std::string, bool> quickShown_; // Settings > View's ticks (a panel not in it: shown)
    std::map<std::string, std::string> pendingView_; // view control values waiting for their cvar (applyPendingViewValues)
    // The studio's panels (Settings > View): Tools, Scene tree, Properties and the game's
    // (QuickEdit::panels, docked under Tools), each closable; kept in "quick_edit" too ("studio").
    std::map<std::string, bool> studioShown_;
    bool studioShown(const std::string& id) const;
    void setStudioShown(const std::string& id, bool on);
    void studioPanelList(bool menu); // the panels' ticks, the engine's then the game's (View menu, Settings > View)
    void studioViewPage(); // the studio settings' View page: the panel list
    void studioMenuBar();  // File, Edit, View, Play, Settings (a click), the level's name
    void shellFileMenu();  // the shell's File (no level): New, Open, Recent, Quit (level_picker.cpp)
    void levelPicker(const ImVec2& size); // the shell's 3D view with no game: recent levels, then every level, as tiles
    bool levelTile(const LevelInfo& level, float width); // one level as a large button; true when clicked
    void closeLevelPopup(); // File > Close level with unsaved edits: asks first
    // Saved layouts (workspaces.h): the console's ed_workspace, a switch applied between frames (custom
    // layouts in the UI come later: docs/design/STUDIO.md).
public:
    // The studio's tabs along the top, each a workspace with its own dock space (editor_studio_tabs.cpp).
    enum class StudioTab { Level, Tables, Ui, Effects, Assets, Ai, Design, Weapons, Playground, Agents, Entity };
    StudioTab studioTab() const { return studioTab_; }
    std::string studioTabName() const; // its name on the bar: "Level", "Weapons", "Playground"...
    // The open level's document, set aside while a tab's own game runs (StudioWorkspace::game) and put
    // back on the way to the Level tab: the edits, undo, the unsaved marks, its file name.
    struct DocumentStash {
        nlohmann::ordered_json doc, saved;
        std::vector<std::string> undo, redo;
        std::string savedAs;
        bool dirty = false;
        int selected = -1;
        std::string level() const { return doc.value("_level", std::string()); }
        nlohmann::ordered_json file() const; // the level as Save would write it (no editor keys)
    };
    DocumentStash stashDocument();             // takes it (the editor has none after)
    void unstashDocument(DocumentStash stash); // before begin(): begin keeps a document of the same level
    void setStudioTab(StudioTab tab); // kept in editor_settings.json; the tab bar follows next frame
    const std::string& uiPanel() const { return uiPanel_; } // the panel the UI tab shows ("" none)
    void setUiPanel(const std::string& name) { uiPanel_ = name; }
    static constexpr const char* kInitialView = "Initial view"; // the built-in default layout
    const std::string& workspace() const { return workspace_; }
    std::vector<std::string> workspaces() const; // the built-in ones, then the saved ones
    bool switchWorkspace(const std::string& name); // false: no such workspace (applied before the next frame)
    bool saveWorkspace(const std::string& name);   // the layout as it is now, under `name` (now current)
    bool removeWorkspace(const std::string& name);
    void applyPendingWorkspace(); // the host's update, before ImGui's frame
private:
    nlohmann::json captureWorkspace() const;
    std::string workspace_ = kInitialView;
    std::string pendingWorkspace_;
    StudioTab studioTab_ = StudioTab::Level;
    std::string uiPanel_;
    bool selectTab_ = true; // the tab bar brings studioTab_ forward next frame (at start, or a switch from code)
    void studioTabBar(ImGuiViewport* vp, float height);
    void levelWorkspace(ImGuiViewport* vp); // the level editor: today's studio
    void tablesWorkspace(ImGuiViewport* vp); // the data tables, full screen
    void uiWorkspace(ImGuiViewport* vp);     // the game's RmlUi panels
    // A tab another library fills (studio_workspace.h): Effects (the particles module), Weapons (the game).
    void filledWorkspace(ImGuiViewport* vp, const char* tab, const char* none);
    void assetsWorkspace(ImGuiViewport* vp);  // the asset viewer, 2D and 3D (asset_viewer.h)
    void brainWorkspace(ImGuiViewport* vp);   // watching an agent think, editing its tree (brain_view.h)
    void mockupWorkspace(ImGuiViewport* vp);  // designs from primitives (mockup.h)
    bool brainRun_ = false;       // the Brain tab's Run: the paused game runs under the studio
    bool brainStep_ = false;      // its Think >: run until the tracked agent thinks once more
    std::uint64_t stepFrom_ = 0;  // the record index the step started at
    int stepFrames_ = 0;          // frames the step has run (it gives up after a while)
public:
    // The game runs under the studio: the Brain tab's Run (or a step), while the tab shows and the game
    // waits paused under the studio (the host asks every frame; editor_host.cpp).
    bool brainSimulates();
    EntityId selectedLive() const; // the live entity selected: a spawned one picked in the tree, else the selected entry's
private:
    void studioStatusBar();
    std::vector<std::string> savedOverrides_; // the game's values of the edit-mode overrides, back when editing ends
    void applyEditCheats(bool editing);
    void drawPlayerStart(Renderer& r);
    bool aim3D_ = false; // the studio 3D view holds the mouse (Esc lets go)
    // The 3D viewport's camera: the fly key goes from its home mode to Fly and back.
    EditorView view_;
    EditorViewMode homeGame_ = EditorViewMode::Game, homeStudio_ = EditorViewMode::Fly;
    bool nudging_ = false, nudgeRecorded_ = false; // the nudge key held (WASD move the selection)
    float nudgeRepeat_ = 0.0f;
    Gizmo gizmo_ = Gizmo::Move;
    int gizmoHover_ = -1, gizmoDrag_ = -1; // handle: 0-2 axes, 3 the rotate ring, 4-6 the move planes (dangine::gizmo3d::kPlane + normal axis)
    glm::vec3 gizmoStartHit_{0.0f}, gizmoLastHit_{0.0f}; // a plane drag: where the ray met the plane at the grab, and last
    glm::vec3 gizmoAnchor_{0.0f}, gizmoDir_{0.0f}, gizmoStartPos_{0.0f}, gizmoStartSize_{1.0f};
    float gizmoLen_ = 1.0f, gizmoStartYaw_ = 0.0f, gizmoStartParam_ = 0.0f, gizmoLastParam_ = 0.0f;
    float gizmoStartPitch_ = 0.0f, gizmoStartRoll_ = 0.0f;
    glm::vec3 scaleStart_{1.0f};     // the selected entity's scale when a scale drag began
    bool gizmoAim_ = false;          // the drag began at the crosshair: the camera holds still and
    glm::vec2 gizmoCursor_{0.0f};    // the mouse moves this cursor (target pixels) instead
    MeshHandle gizmoMeshes_[4] = {}; // arrow, scale handle, ring, cube (made on first draw)
    // The Place tool's ghost (editor_ghost.cpp).
    float placeYaw_ = 0.0f; // world aligned until Rotate left turns it
    EditState state_ = EditState::Select;
    bool shell_ = false; // setShell
    bool picker_ = false; // setPicker
    bool gameShown_ = false; // gameFrame ran in the last ImGui pass
    bool gamePlaying_ = false, gameFocused_ = false; // setGamePlaying, setGameFocused
    bool gameHud_ = true; // setGameHud
    bool closeLevel_ = false;      // takeCloseLevel
    bool tabGame_ = false;         // takeTabGame
    std::string tabGameOwner_;     // setTabGameOwner
    bool closeAsk_ = false;        // Close level's confirmation is open
    std::vector<LevelInfo> pickerLevels_; // listed when the picker shows
    std::string modeId_;
    const EditorHooks::Mode* currentMode() const; // the Mode state's, else null
    int ghostDrawn_ = 0;     // last frame's ghost: 0 none, 1 may go there, 2 refused (watch ed_ghost)
    std::map<std::string, std::vector<LookMesh>> ghostParts_; // by prefab: its look's meshes (prefab_look.h)
    std::map<std::string, std::string> ghostWhat_;            // by prefab: what its ghost is made of (ed_cursor)
    mutable std::set<std::pair<int, int>> takenCells_; // the placed footprints' grid cells
    mutable std::uint64_t takenFor_ = 0;                 // the document revision they were counted at
    const std::vector<LookMesh>& ghostPartsOf(Renderer& r, const std::string& prefab);
    std::optional<glm::vec3> ghostPoint() const; // the level point under the cursor or the crosshair
    void drawPlaceGhost(Renderer& r);
    bool chipDrag_ = false, chipOverView_ = false; // the blockout chip being dragged (over the 3D view)
    glm::vec3 chipBase_{0.0f};
    float chipYaw_ = 0.0f;
    float blockDistance_ = 6.0f; // how far ahead a dragged block lands
    int blockTex_ = 0;
    float paintMs_ = 0.0f, lastPaintMs_ = 0.0f;
    int paints_ = 0, lastPaints_ = 0;
    bool looking_ = false;      // the right button captured the mouse to look around
    OrthoView views_[3] = {
        {"Top", {1, 0, 0}, {0, 0, 1}},
        {"Front", {1, 0, 0}, {0, -1, 0}},
        {"Side", {0, 0, -1}, {0, -1, 0}},
    };
    // A drag in progress: where the cursor and the selection started.
    OrthoView* orthoDrag_ = nullptr;
    OrthoView* paintDrag_ = nullptr;
    glm::vec2 dragFrom_{0.0f}, dragStartPos_{0.0f};
    glm::vec3 dragBase_{0.0f};
    bool dragRecorded_ = false;
    OrthoView* orthoGizmoView_ = nullptr; // an ortho gizmo drag: its view and handle
    int orthoHandle_ = -1;
    glm::vec3 orthoStartPos_{0.0f}, orthoStartSize_{1.0f};
    float orthoStartYaw_ = 0.0f, orthoStartAngle_ = 0.0f;
    // Raise / Lower painting: strokes while the button is held, spaced along the way; one undo step.
    bool painting_ = false, paintRecorded_ = false;
    glm::vec2 lastStroke_{0.0f};
};

} // namespace dangine
