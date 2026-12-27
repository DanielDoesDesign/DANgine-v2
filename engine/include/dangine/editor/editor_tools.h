#pragma once
// The level editor's tools and selection actions, as data (editor_tools.cpp). The Tools panel
// (studio) and the in-game Edit mode window show only what applies: tools by the kind of level
// open (grid dungeon / outdoor terrain), grouped Select & transform / Paint / Terrain / Blockout /
// Place; the current tool's options under it (the mode bar); and the actions for what is selected
// (entity, block). The status bar shows the tool's hint and what is under the cursor.
//
// Keys: 1-9 number the tools that apply to the level, in the panel's order (group, then table
// order). Selection never renumbers them: a tool that needs a selection it does not have is shown
// greyed with its reason, not hidden. Each button shows its key.
//
// Adding a tool (a later stream: "Floor height", "Slope", "Chamfer"...): append an EditorTool to
// the table in Editor::toolTable() (editor_tools.cpp), e.g.
//
//     t.push_back({.id = "floorheight", .label = "Floor height", .glyph = "_-", .group = ToolGroup::Paint,
//                  .summary = "Raise or lower a grid tile's floor",
//                  .hint = "Click a floor tile to lift it one step. Shift lowers.",
//                  .levels = edtool::Grid, .acts = edtool::Tile,
//                  .options = [](Editor& ed) { ed.floorStepUi(); },   // the mode bar (optional)
//                  .use = [](Editor& ed, const EditorHit& h) { ed.liftFloor(h.tile, h.shift ? -1 : 1); }});
//
// `use` runs for a left click in the 3D view (along the cursor or crosshair) or in the Top view,
// and with `.drags = true` again along a held drag. The lambdas are written inside a member
// function of Editor, so they may reach its private parts; give them a small Editor member
// (in your own editor_<stream>.cpp) rather than long bodies here. The table gives the console and
// tests the tool for free: `edit tool <id>`, `ed_tools`, and the watch ed_tool_<id>.
// Actions on the selection (Duplicate, Lift, "Assign animation"...) are EditorAction entries in
// Editor::actionTable(), shown when the selection is one of `selection`.
#include <glm/glm.hpp>

#include <functional>

namespace dangine {

class Editor;

// The editor's opt-in modules (bit flags). The core is always there: the 3D view, Select and Place,
// the gizmo, the scene tree and properties, save and load, undo and the console. A game picks the
// rest in its EditorLayer (editor_host.h); an Editor made directly has them all.
namespace edmod {
enum Module : unsigned {
    Ortho = 1,       // the studio's Top / Front / Side views (and Frame)
    GridTools = 2,   // grid dungeon painting: wall, floor, height, slope, chamfer, storeys, grow
    Sculpt = 4,      // outdoor terrain: raise, lower
    Blocks = 8,      // blockout boxes and ramps: the tool and its actions
    Thumbnails = 16, // pictures in the Place palette
    All = 31, // (the data tables are core: the studio's Tables tab, Quick Edit's window)
};
} // namespace edmod

namespace edtool {
// The kind of level open (bit flags, for EditorTool::levels).
enum Level : unsigned { Grid = 1, Terrain = 2, AnyLevel = Grid | Terrain };
// What is selected or under the cursor (bit flags).
enum Target : unsigned { Nothing = 1, EntityId = 2, Block = 4, Tile = 8, Ground = 16, AnyTarget = 0xffu };
const char* targetName(unsigned target); // "entity", "block"... (one bit)
} // namespace edtool

// The panel's sections, in this order.
enum class ToolGroup { Select, Paint, Terrain, Blockout, Place };
const char* toolGroupName(ToolGroup g);

// Where a tool is used: the floor, terrain, wall or block top the cursor points at.
struct EditorHit {
    glm::vec3 point{0.0f};
    glm::ivec2 tile{-1}; // grid tile (-1: none, e.g. terrain)
    bool wall = false;   // a grid wall or a block's side
    bool shift = false;  // Shift held: the tool's opposite (Raise lowers)
};

struct EditorTool {
    const char* id = "";      // console / watch name: edit tool <id>, ed_tool_<id>
    const char* label = "";   // the button
    const char* glyph = "";   // a short ASCII mark before the label
    ToolGroup group = ToolGroup::Select;
    const char* summary = ""; // the tooltip: one line
    const char* hint = "";    // the status bar: what the mouse does with this tool
    const char* controls = ""; // the help overlay, one control per line: "Left drag: raise", "Shift: lower"
    unsigned levels = edtool::AnyLevel;     // the kinds of level it is shown for
    unsigned selection = edtool::AnyTarget; // usable only with this selected (else greyed, with the reason)
    unsigned acts = edtool::AnyTarget;      // what a click works on (the status bar says when the cursor is elsewhere)
    std::function<void(Editor&)> options;   // the mode bar under it (ImGui widgets), optional
    // New tools: what a click does (the built-in seven are Editor::act / actAt). Optional.
    std::function<void(Editor&, const EditorHit&)> use;
    bool drags = false; // `use` repeats along a held drag (painting, sculpting)
    unsigned module = 0; // the edmod module it belongs to (0: the core)
};

// Something to do to the selection: a button in the panel's Selection section.
struct EditorAction {
    const char* id = "";
    const char* label = "";
    const char* key = ""; // its shortcut, shown on the button ("" none)
    const char* tip = "";
    unsigned selection = edtool::EntityId | edtool::Block; // shown for these selections
    std::function<void(Editor&)> run;
    std::function<bool(const Editor&)> on; // drawn pressed (a mode: Move / Rotate / Scale), optional
    bool studioOnly = false;
    unsigned module = 0; // the edmod module it belongs to (0: the core)
};

// The console's ed_tools and the watches ed_tool (the current tool's index), ed_tool_<id>
// (0 hidden, 1 shown, 2 shown but greyed: needs a selection, 3 current) and ed_action_<id> (1 shown).
void registerEditorTools(Editor& editor);

} // namespace dangine
