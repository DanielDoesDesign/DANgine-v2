// The level editor's tools and selection actions as data, and the panel built from them
// (editor_tools.h says how to add one).
#include <dangine/editor/editor.h>
#include <dangine/editor/editor_tools.h>

#include <dangine/player.h>
#include <dangine/profiler.h>
#include <dangine/editor/thumbnails.h>

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <format>
#include <utility>

namespace dangine {

using json = nlohmann::ordered_json;

const char* edtool::targetName(unsigned target) {
    switch (target) {
    case Nothing: return "nothing";
    case EntityId: return "entity";
    case Block: return "block";
    case Tile: return "tile";
    case Ground: return "terrain";
    default: return "?";
    }
}

const char* toolGroupName(ToolGroup g) {
    static constexpr const char* kNames[] = {"Select & transform", "Paint", "Terrain", "Blockout", "Place"};
    return kNames[static_cast<int>(g)];
}

const std::vector<EditorTool>& Editor::toolTable() {
    using namespace edtool;
    // The built-in seven first, in Editor::Tool's order (their index is the enum's value).
    static const std::vector<EditorTool> table = [] {
        std::vector<EditorTool> t;
        t.push_back({.id = "select", .label = "Select", .glyph = "[]", .group = ToolGroup::Select,
                     .summary = "Pick an entity or block, then move, turn or scale it",
                     .hint = "Click an entity or block to select it; drag the gizmo handles to move it.",
                     .controls = "Left click: select\nLeft drag on a handle: move / rotate / scale\nT / Y / U: move / rotate / scale gizmo\n"
                                 "Hold Left Ctrl: the full gizmo (up / down arrow, pitch and roll rings)\n"
                                 "Arrows: nudge   R: rotate   Del: delete   Ctrl+D: duplicate",
                     .acts = edtool::EntityId | Block,
                     .options = [](Editor& ed) { ImGui::SliderFloat("Snap", &ed.snap_, 0.05f, 2.0f, "%.2f m"); }});
        t.push_back({.id = "place", .label = "Place prefab", .glyph = "+", .group = ToolGroup::Place,
                     .summary = "Drop the chosen prefab (monster, item, light...) on the floor",
                     .hint = "Click the floor to place the chosen prefab there (it faces away from you).",
                     .controls = "Left click: place the prefab\nPanel: choose the prefab",
                     .acts = Tile | Ground | Block,
                     .options = [](Editor& ed) { ed.placeUi(); }});
        t.push_back({.id = "wall", .label = "Paint wall", .glyph = "#", .group = ToolGroup::Paint,
                     .summary = "Turn grid floor tiles into walls",
                     .hint = "Click or drag over floor tiles to wall them in.",
                     .controls = "Left click / drag: floor tile -> wall",
                     .levels = Grid, .acts = Tile});
        t.push_back({.id = "floor", .label = "Paint floor", .glyph = "_", .group = ToolGroup::Paint,
                     .summary = "Open grid walls into floor; past the edge the grid grows",
                     .hint = "Click or drag over walls to open them into floor; past the grid's edge it grows.",
                     .controls = "Left click / drag: wall -> floor\nPast the edge: grows the grid",
                     .levels = Grid, .acts = Tile});
        t.push_back({.id = "raise", .label = "Raise terrain", .glyph = "/\\", .group = ToolGroup::Terrain,
                     .summary = "Push the outdoor ground up into hills",
                     .hint = "Click and drag on the terrain to raise it. Shift lowers. Wheel: brush size.",
                     .controls = "Left drag: raise the ground\nShift + drag: lower it\nWheel: brush size",
                     .levels = Terrain, .acts = Ground,
                     .options = [](Editor& ed) { ed.terrainBrushUi(); }, .drags = true});
        t.push_back({.id = "lower", .label = "Lower terrain", .glyph = "\\/", .group = ToolGroup::Terrain,
                     .summary = "Dig the outdoor ground down into hollows",
                     .hint = "Click and drag on the terrain to lower it. Shift raises. Wheel: brush size.",
                     .controls = "Left drag: lower the ground\nShift + drag: raise it\nWheel: brush size",
                     .levels = Terrain, .acts = Ground,
                     .options = [](Editor& ed) { ed.terrainBrushUi(); }, .drags = true});
        t.push_back({.id = "block", .label = "Block", .glyph = "[#]", .group = ToolGroup::Blockout,
                     .summary = "Blockout boxes and ramps: rough walls, steps, platforms",
                     .hint = "Click the floor (or a block's top) to add a block; or drag the chip into the 3D view.",
                     .controls = "Left click: add a block\nDrag the chip: place it in the air (wheel: distance)\n"
                                 "PgUp / PgDn: lift / lower the selected block",
                     .acts = Tile | Ground | Block,
                     .options = [](Editor& ed) {
                         ImGui::SliderFloat("Snap", &ed.snap_, 0.05f, 2.0f, "%.2f m");
                         ed.blockoutUi();
                     }});
        // Shape tools (editor_vertical.cpp), after the built-in seven.
        t.push_back({.id = "height", .label = "Height", .glyph = "_-", .group = ToolGroup::Paint,
                     .summary = "Lift or sink a floor tile; with Ceiling ticked, raise ceilings (dig up)",
                     .hint = "Click a floor tile to lift it one step. Shift sinks it. Tick Ceiling to raise or lower ceilings.",
                     .controls = "Left click: floor up one step\nShift + click: down\nCeiling ticked: the ceiling instead",
                     .levels = Grid, .acts = Tile,
                     .options = [](Editor& ed) { ed.shapeUi(0); },
                     .use = [](Editor& ed, const EditorHit& h) { ed.liftTile(h.tile, h.shift ? -ed.shapeStep_ : ed.shapeStep_); }});
        t.push_back({.id = "slope", .label = "Slope", .glyph = "/_", .group = ToolGroup::Paint,
                     .summary = "Tilt a run of tiles into a ramp or a sloping corridor",
                     .hint = "Click the first tile, then the last tile in the same row or column: the run slopes by Rise per tile.",
                     .controls = "Left click: start tile\nLeft click again: end tile (same row or column)\nRise per tile: negative slopes down",
                     .levels = Grid, .acts = Tile,
                     .options = [](Editor& ed) { ed.shapeUi(1); },
                     .use = [](Editor& ed, const EditorHit& h) { ed.slopeClick(h.tile); }});
        t.push_back({.id = "chamfer", .label = "Chamfer", .glyph = "/|", .group = ToolGroup::Paint,
                     .summary = "Cut a tile's corner at 45 degrees",
                     .hint = "Click near a tile's corner to cut it (half). Again: a full cut. Again: no cut.",
                     .controls = "Left click near a corner: half cut -> full cut -> none",
                     .levels = Grid, .acts = Tile,
                     .use = [](Editor& ed, const EditorHit& h) { ed.chamferAt(h.tile, h.point); }});
        for (EditorTool& x : t) { // the opt-in modules (edmod)
            const std::string_view id = x.id;
            if (id == "wall" || id == "floor" || id == "height" || id == "slope" || id == "chamfer") x.module = edmod::GridTools;
            else if (id == "raise" || id == "lower") x.module = edmod::Sculpt;
            else if (id == "block") x.module = edmod::Blocks;
        }
        return t;
    }();
    return table;
}

const std::vector<EditorAction>& Editor::actionTable() {
    using namespace edtool;
    static const std::vector<EditorAction> table = [] {
        std::vector<EditorAction> a;
        const auto mode = [&](const char* id, const char* label, const char* key, Gizmo g, const char* tip) {
            a.push_back({.id = id, .label = label, .key = key, .tip = tip,
                         .run = [g](Editor& ed) { ed.gizmo_ = g; },
                         .on = [g](const Editor& ed) { return ed.gizmo_ == g; }});
        };
        mode("move", "Move", "T", Gizmo::Move, "Gizmo: arrows drag it along an axis, squares across a plane (hold Left Ctrl: up / down too)");
        mode("rotate", "Rotate", "Y", Gizmo::Rotate, "Gizmo: the ring turns it about its base (hold Left Ctrl: pitch and roll rings too)");
        mode("scale", "Scale", "U", Gizmo::Scale, "Gizmo: entities grow evenly, blocks along each axis");
        a.push_back({.id = "turn", .label = "Turn", .key = "R", .tip = "Turn it: entities 15 degrees, blocks 90 (Shift+R back)",
                     .run = [](Editor& ed) { ed.rotate(ed.blockSel_ ? 90.0f : 15.0f); }});
        a.push_back({.id = "lift", .label = "Lift", .key = "PgUp", .tip = "Raise the block one snap step",
                     .selection = Block, .run = [](Editor& ed) { ed.raise(ed.snap_); }});
        a.push_back({.id = "drop", .label = "Lower", .key = "PgDn", .tip = "Lower the block one snap step",
                     .selection = Block, .run = [](Editor& ed) { ed.raise(-ed.snap_); }});
        a.push_back({.id = "shape", .label = "Box / ramp", .tip = "Switch the block between a box and a ramp",
                     .selection = Block, .run = [](Editor& ed) {
                         json* b = ed.item();
                         if (!b) return;
                         ed.edit(false);
                         (*b)["shape"] = b->value("shape", std::string("box")) == "ramp" ? "box" : "ramp";
                         ed.changed();
                     }});
        a.push_back({.id = "duplicate", .label = "Duplicate", .key = "Ctrl+D", .tip = "A copy beside it, selected",
                     .run = [](Editor& ed) { ed.duplicate(); }});
        a.push_back({.id = "delete", .label = "Delete", .key = "Del", .tip = "Remove it from the level",
                     .run = [](Editor& ed) { ed.remove(); }});
        a.push_back({.id = "frame", .label = "Frame", .key = "F", .tip = "Centre the ortho views on it",
                     .run = [](Editor& ed) { ed.frameViews_ = true; }, .studioOnly = true});
        a.push_back({.id = "properties", .label = "Properties", .tip = "Its parameters, in the Properties panel",
                     .selection = edtool::EntityId, .run = [](Editor&) { ImGui::SetWindowFocus("Properties"); }, .studioOnly = true});
        for (EditorAction& x : a) { // the opt-in modules (edmod)
            const std::string_view id = x.id;
            if (id == "lift" || id == "drop" || id == "shape") x.module = edmod::Blocks;
            else if (id == "frame") x.module = edmod::Ortho;
        }
        return a;
    }();
    return table;
}

const EditorTool& Editor::currentTool() const {
    const auto& t = toolTable();
    const auto i = static_cast<std::size_t>(tool_);
    return t[i < t.size() ? i : 0];
}

unsigned Editor::levelKind() const {
    if (!doc_.is_object()) return 0;
    return (doc_.contains("grid") ? edtool::Grid : 0u) | (doc_.contains("terrain") ? edtool::Terrain : 0u);
}

unsigned Editor::selectionKind() const {
    if (!const_cast<Editor*>(this)->item()) return edtool::Nothing;
    return blockSel_ ? edtool::Block : edtool::EntityId;
}

std::vector<int> Editor::visibleTools() const {
    const auto& t = toolTable();
    const unsigned kind = levelKind();
    std::vector<int> out;
    for (int i = 0; i < static_cast<int>(t.size()); ++i) {
        const unsigned levels = t[static_cast<std::size_t>(i)].levels;
        if (!has(t[static_cast<std::size_t>(i)].module)) continue;
        if ((levels & kind) || levels == edtool::AnyLevel) out.push_back(i);
    }
    std::stable_sort(out.begin(), out.end(), [&](int a, int b) {
        return t[static_cast<std::size_t>(a)].group < t[static_cast<std::size_t>(b)].group;
    });
    return out;
}

bool Editor::toolUsable(int index) const {
    const auto shown = visibleTools();
    if (std::find(shown.begin(), shown.end(), index) == shown.end()) return false;
    return (toolTable()[static_cast<std::size_t>(index)].selection & selectionKind()) != 0;
}

bool Editor::actionShown(int index) const {
    const EditorAction& a = actionTable()[static_cast<std::size_t>(index)];
    return (a.selection & selectionKind()) && (!a.studioOnly || studio_) && has(a.module);
}

bool Editor::setTool(std::string_view id, std::string* why) {
    const auto& t = toolTable();
    for (int i = 0; i < static_cast<int>(t.size()); ++i) {
        if (id != t[static_cast<std::size_t>(i)].id) continue;
        if (!toolUsable(i)) {
            if (why) *why = std::format("{} is not for this level or selection", t[static_cast<std::size_t>(i)].label);
            return false;
        }
        tool_ = static_cast<Tool>(i);
        return true;
    }
    if (why) *why = std::format("no tool '{}'", id);
    return false;
}

std::string Editor::toolsText() const {
    const auto& t = toolTable();
    std::string out = std::format("level:{}{}  selected: {}\n", levelKind() & edtool::Grid ? " grid" : "",
                                  levelKind() & edtool::Terrain ? " terrain" : "", edtool::targetName(selectionKind()));
    int key = 1;
    for (int i : visibleTools()) {
        const EditorTool& tool = t[static_cast<std::size_t>(i)];
        out += std::format("{} {} {:<8} {}{}\n", i == static_cast<int>(tool_) ? '*' : ' ', key++, tool.id, toolGroupName(tool.group),
                           toolUsable(i) ? "" : " (needs a selection)");
    }
    out += "actions:";
    for (int i = 0; i < static_cast<int>(actionTable().size()); ++i) {
        if (actionShown(i)) out += std::string(" ") + actionTable()[static_cast<std::size_t>(i)].id;
    }
    return out + "\n";
}

unsigned Editor::underCursor(std::string* label) const {
    const Camera& cam = viewCamera();
    const bool crosshair = input().mouseCaptured() && !looking_;
    if (!crosshair && !cursorRay_) return edtool::Nothing;
    const glm::vec3 o = crosshair ? cam.position : cursorO_, d = crosshair ? cam.forward() : cursorD_;
    const auto say = [&](std::string s) {
        if (label) *label = std::move(s);
    };
    if (const int e = pickEntity(o, d); e >= 0) {
        const json* j = const_cast<Editor*>(this)->entry(e);
        say(std::format("{} #{}", j ? j->value("type", "entity") : "entity", e));
        return edtool::EntityId;
    }
    const std::optional<Hit> hit = castRay(o, d);
    if (const int b = pickBlock(o, d); b >= 0) {
        say(std::format("block #{}", b));
        return edtool::Block;
    }
    if (!hit) return say("nothing"), edtool::Nothing;
    if (scene_->world.terrain) return say(std::format("terrain {:.1f}, {:.1f}", hit->point.x, hit->point.z)), edtool::Ground;
    say(std::format("{} tile {}, {}", hit->wall ? "wall" : "floor", hit->tile.x, hit->tile.y));
    return edtool::Tile;
}

std::string Editor::mouseLine() const {
    const EditorTool& t = currentTool();
    const Camera& cam = viewCamera();
    const bool crosshair = input().mouseCaptured() && !looking_;
    const glm::vec3 o = crosshair ? cam.position : (cursorRay_ ? cursorO_ : glm::vec3(0.0f)), d = crosshair ? cam.forward() : (cursorRay_ ? cursorD_ : glm::vec3(0.0f));
    const int now = ImGui::GetFrameCount();
    const std::uint64_t rev = revision_ + reloads_ * 1000003u;
    if (mouseCache_.fresh(o, d, rev, static_cast<int>(tool_), now)) return mouseCache_.text; // the same ray, tool and level
    std::string under;
    DANGINE_ZONE("cursor line");
    const unsigned kind = underCursor(&under);
    std::string line = std::format("{}: {}", t.label, t.hint);
    if (!under.empty()) {
        line += std::format("   [cursor: {}]", under);
        if (!(t.acts & kind)) line += std::format(" - {} does nothing here", t.label);
    }
    mouseCache_ = {o, d, rev, static_cast<int>(tool_), now, line};
    return line;
}

bool Editor::toolDrags() const { return currentTool().drags; }

float Editor::sculptHeight() const {
    const bool shift = input().down(Key::LShift) || input().down(Key::RShift) || ImGui::GetIO().KeyShift;
    return (tool_ == Tool::Lower ? -strength_ : strength_) * (shift ? -1.0f : 1.0f);
}

void Editor::useTool(Hit hit) {
    const EditorTool& t = currentTool();
    if (!t.use) return;
    hit.shift = input().down(Key::LShift) || input().down(Key::RShift) || ImGui::GetIO().KeyShift;
    t.use(*this, hit);
}

void Editor::wheelBrush(float notches) {
    if (notches == 0.0f || (tool_ != Tool::Raise && tool_ != Tool::Lower)) return;
    brush_ = std::clamp(brush_ * std::pow(1.15f, notches), 1.0f, 16.0f);
    status_ = std::format("Brush {:.1f} m", brush_);
}

void Editor::terrainBrushUi() {
    ImGui::SliderFloat("Brush", &brush_, 1.0f, 16.0f, "%.1f m");
    ImGui::SetItemTooltip("Radius of the bump each stroke makes (wheel over the 3D view)");
    ImGui::SliderFloat("Strength", &strength_, 0.1f, 4.0f, "%.2f m");
    ImGui::SetItemTooltip("How far each stroke moves the ground; a drag adds strokes along the way");
}

void Editor::placeUi() {
    ImGui::InputTextWithHint("##filter", "filter prefabs", prefabFilter_, sizeof(prefabFilter_));
    if (thumbs_) {
        if (ImGui::BeginChild("##palette", ImVec2(-1, 320))) prefabPalette(*thumbs_, prefab_, prefabFilter_, 56.0f);
        ImGui::EndChild();
    } else if (ImGui::BeginListBox("##prefabs", ImVec2(-1, 220))) {
        const auto& names = scene_->prefabs.list();
        for (int i = 0; i < static_cast<int>(names.size()); ++i) {
            const std::string n(names[static_cast<std::size_t>(i)]);
            if (prefabFilter_[0] && n.find(prefabFilter_) == std::string::npos) continue;
            if (ImGui::Selectable(n.c_str(), i == prefab_)) prefab_ = i;
        }
        ImGui::EndListBox();
    }
}

// The panel: the tools that apply, grouped, each with its key; the current tool's options (the
// mode bar); then the actions for the selection.
void Editor::toolsUi() {
    toolListUi();
    if (quick_.panels.empty()) gameToolsUi(); // else in the game's panels, docked under Tools
    selectionActionsUi();
}

void Editor::toolListUi() {
    const auto& table = toolTable();
    const auto shown = visibleTools();
    const float em = ImGui::GetFontSize();
    int group = -1;
    for (std::size_t k = 0; k < shown.size(); ++k) {
        const int i = shown[k];
        const EditorTool& t = table[static_cast<std::size_t>(i)];
        if (static_cast<int>(t.group) != group) {
            group = static_cast<int>(t.group);
            ImGui::SeparatorText(toolGroupName(t.group));
        }
        const bool usable = toolUsable(i);
        ImGui::PushID(i);
        ImGui::BeginDisabled(!usable);
        const ImVec2 at = ImGui::GetCursorScreenPos();
        if (ImGui::Selectable("##tool", tool_ == static_cast<Tool>(i), 0, ImVec2(0, em * 1.4f))) tool_ = static_cast<Tool>(i);
        ImGui::EndDisabled();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
            ImGui::SetTooltip("%s\n%s", t.summary, usable ? t.hint : "Select something it works on first.");
        }
        // Key, glyph and label in columns over the selectable.
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float y = at.y + em * 0.2f;
        const ImU32 dim = ImGui::GetColorU32(ImGuiCol_TextDisabled), text = ImGui::GetColorU32(usable ? ImGuiCol_Text : ImGuiCol_TextDisabled);
        if (k < 9) dl->AddText(ImVec2(at.x + em * 0.3f, y), dim, std::format("{}", k + 1).c_str());
        dl->AddText(ImVec2(at.x + em * 1.5f, y), text, t.glyph);
        dl->AddText(ImVec2(at.x + em * 3.5f, y), text, t.label);
        ImGui::PopID();
    }
    const EditorTool& cur = currentTool();
    ImGui::SeparatorText(std::format("{} options", cur.label).c_str());
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextDisabled("%s", cur.hint);
    ImGui::PopTextWrapPos();
    if (cur.options) cur.options(*this);
    if (cur.levels == edtool::Grid) storeyUi(); // painting and shaping: which storey
}

void Editor::gameToolsUi() {
    if (editorToolControls().empty() && !hooks_.tools) return;
    ImGui::PushStyleColor(ImGuiCol_Text, editorGameColour()); // the game's own, in its colour
    ImGui::SeparatorText("Game tools");
    ImGui::PopStyleColor();
    for (const EditorSetting& o : editorToolControls()) editorSettingWidget(o);
    if (hooks_.tools) hooks_.tools(*scene_);
}

void Editor::selectionActionsUi() {
    const unsigned sel = selectionKind();
    if (sel == edtool::Nothing) {
        ImGui::SeparatorText("Selection");
        ImGui::TextDisabled("Nothing selected: Select, then click an entity or block.");
        return;
    }
    const json* it = item();
    const std::string what = sel == edtool::Block ? std::format("Block #{} ({})", selected_, it->value("shape", std::string("box")))
                                                  : std::format("{} #{}", it->value("type", std::string("entity")), selected_);
    ImGui::SeparatorText(what.c_str());
    const auto& actions = actionTable();
    const float right = ImGui::GetContentRegionAvail().x + ImGui::GetCursorScreenPos().x;
    bool first = true;
    for (int i = 0; i < static_cast<int>(actions.size()); ++i) {
        if (!actionShown(i)) continue;
        const EditorAction& a = actions[static_cast<std::size_t>(i)];
        const std::string label = a.key[0] ? std::format("{}  {}##{}", a.label, a.key, a.id) : std::format("{}##{}", a.label, a.id);
        const float w = ImGui::CalcTextSize(label.c_str(), nullptr, true).x + ImGui::GetStyle().FramePadding.x * 2.0f;
        if (!first) {
            ImGui::SameLine();
            if (ImGui::GetCursorScreenPos().x + w > right) ImGui::NewLine();
        }
        first = false;
        const bool on = a.on && a.on(*this);
        if (on) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetColorU32(ImGuiCol_ButtonActive));
        if (ImGui::Button(label.c_str())) a.run(*this);
        if (on) ImGui::PopStyleColor();
        ImGui::SetItemTooltip("%s", a.tip);
    }
}

void registerEditorTools(Editor& editor) {

    Editor* ed = &editor;
    watch("ed_tool", [ed] { return !ed->hasScene() ? 0.0 : static_cast<double>(static_cast<int>(ed->tool())); }, "editor: the current tool (index in the tool table)");
    watch("ed_tools_shown", [ed] { return !ed->hasScene() ? 0.0 : static_cast<double>(ed->visibleTools().size()); }, "editor: tools shown for this level");
    for (int i = 0; i < static_cast<int>(Editor::toolTable().size()); ++i) {
        const EditorTool& t = Editor::toolTable()[static_cast<std::size_t>(i)];
        watch(std::format("ed_tool_{}", t.id), [ed, i] {
            const auto v = ed->visibleTools();
            if (std::find(v.begin(), v.end(), i) == v.end()) return 0.0;
            if (static_cast<int>(ed->tool()) == i) return 3.0;
            return ed->toolUsable(i) ? 1.0 : 2.0;
        }, std::format("editor: {} tool: 0 hidden, 1 shown, 2 greyed, 3 current", t.label));
    }
    for (int i = 0; i < static_cast<int>(Editor::actionTable().size()); ++i) {
        const EditorAction& a = Editor::actionTable()[static_cast<std::size_t>(i)];
        watch(std::format("ed_action_{}", a.id), [ed, i] { return ed->active() && ed->actionShown(i) ? 1.0 : 0.0; },
              std::format("editor: the {} action is offered for the selection", a.label));
    }
    console().addCommand("ed_tools", "the editor's tools for this level (keys, * current) and the selection's actions",
                                  [ed](const Console::Args&, std::string& out) {
                                      out += ed->active() ? ed->toolsText() : "not editing (edit on)\n";
                                  });
}

void Editor::helpUi() {
    if (!helpOpen_) return;
    ImGui::SetNextWindowSize(ImVec2(ImGui::GetFontSize() * 26.0f, ImGui::GetFontSize() * 30.0f), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Editor help (F1)", &helpOpen_)) {
        ImGui::End();
        return;
    }
    const auto& table = toolTable();
    const EditorTool& cur = currentTool();
    ImGui::SeparatorText(std::format("{} (current tool)", cur.label).c_str());
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextUnformatted(cur.summary);
    ImGui::TextDisabled("%s", cur.controls);
    ImGui::SeparatorText("Everywhere");
    ImGui::TextDisabled("Right drag (3D): look around; WASD flies\n"
                        "Right click: this tool and action menu\n"
                        "Middle / right drag (Top, Front, Side): pan; wheel: zoom\n"
                        "1-9: tools in panel order   Ctrl+Z / Ctrl+Y: undo / redo\n"
                        "Ctrl+S: save   Ctrl+D: duplicate   F1: this window");
    ImGui::SeparatorText("Tools for this level");
    const auto shown = visibleTools();
    for (std::size_t k = 0; k < shown.size(); ++k) {
        const EditorTool& t = table[static_cast<std::size_t>(shown[k])];
        ImGui::Text("%s %-14s", k < 9 ? std::format("{}", k + 1).c_str() : " ", t.label);
        ImGui::SameLine();
        ImGui::TextDisabled("%s", t.summary);
    }
    const auto& actions = actionTable();
    bool any = false;
    for (int i = 0; i < static_cast<int>(actions.size()); ++i) {
        if (!actionShown(i)) continue;
        if (!any) ImGui::SeparatorText("The selection");
        any = true;
        const EditorAction& a = actions[static_cast<std::size_t>(i)];
        ImGui::Text("%-8s %s", a.key, a.label);
        ImGui::SameLine();
        ImGui::TextDisabled("%s", a.tip);
    }
    if (!any) {
        ImGui::SeparatorText("The selection");
        ImGui::TextDisabled("Nothing selected: Select, then click an entity or block for its actions.");
    }
    ImGui::PopTextWrapPos();
    ImGui::End();
}

void Editor::contextMenuUi() {
    if (std::exchange(openContext_, false)) ImGui::OpenPopup("##editor_context");
    if (!ImGui::BeginPopup("##editor_context")) return;
    const auto& table = toolTable();
    const auto shown = visibleTools();
    ImGui::TextDisabled("Tools");
    for (std::size_t k = 0; k < shown.size(); ++k) {
        const int i = shown[k];
        const EditorTool& t = table[static_cast<std::size_t>(i)];
        const std::string key = k < 9 ? std::format("{}", k + 1) : std::string();
        if (ImGui::MenuItem(t.label, key.c_str(), static_cast<int>(tool_) == i, toolUsable(i))) tool_ = static_cast<Tool>(i);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", t.summary);
    }
    const auto& actions = actionTable();
    bool any = false;
    for (int i = 0; i < static_cast<int>(actions.size()); ++i) {
        if (!actionShown(i)) continue;
        if (!any) ImGui::Separator(), ImGui::TextDisabled("Selection");
        any = true;
        const EditorAction& a = actions[static_cast<std::size_t>(i)];
        if (ImGui::MenuItem(a.label, a.key, a.on && a.on(*this)) && a.run) a.run(*this);
        if (ImGui::IsItemHovered() && a.tip[0]) ImGui::SetTooltip("%s", a.tip);
    }
    if (doc_.contains("grid")) {
        ImGui::Separator();
        if (ImGui::BeginMenu(std::format("Storey: {}", storey_ == 0 ? std::string("ground") : std::format("{}", storey_)).c_str())) {
            for (int s = 0; s < storeyCount(); ++s)
                if (ImGui::MenuItem(s == 0 ? "ground" : std::format("storey {}", s).c_str(), nullptr, s == storey_)) setStorey(s);
            if (ImGui::MenuItem("Add storey")) addStorey();
            ImGui::EndMenu();
        }
    }
    ImGui::Separator();
    if (ImGui::MenuItem("Help", "F1", helpOpen_)) helpOpen_ = !helpOpen_;
    ImGui::EndPopup();
}

} // namespace dangine
