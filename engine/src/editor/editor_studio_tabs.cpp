// The studio's tabs along the top (docs/design/STUDIO.md): Level (the level editor), Tables (the data
// tables, full screen), UI (the game's RmlUi panels) and Effects (particle effects, from the particles
// module's editor through studio_workspace.h). Each tab is a workspace: its own dock space,
// so each keeps its own layout in the one ImGui file. The tabs and the Tables and UI workspaces are the
// same for every game; only the Level tab's contents come from the game (its panels, tools, prefabs).
#include <dangine/editor/editor.h>
#include <dangine/editor/asset_viewer.h>
#include <dangine/editor/audio_player.h>
#include <dangine/editor/brain_view.h>
#include <dangine/editor/editor_look.h>
#include <dangine/editor/frames.h>
#include <dangine/editor/mockup.h>
#include <dangine/ai/brain_trace.h>
#include <dangine/editor/data_tables_window.h>
#include <dangine/editor/studio_workspace.h>
#include <dangine/ui_preview.h>

#include <imgui.h>
#include <imgui_internal.h> // DockBuilder, BeginViewportSideBar

#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <optional>
#include <vector>

namespace dangine {

namespace {

const char* tabName(Editor::StudioTab tab) {
    switch (tab) {
    case Editor::StudioTab::Tables: return "Tables";
    case Editor::StudioTab::Ui: return "UI";
    case Editor::StudioTab::Effects: return "Effects";
    case Editor::StudioTab::Assets: return "Assets";
    case Editor::StudioTab::Ai: return "AI";
    case Editor::StudioTab::Design: return "Design";
    case Editor::StudioTab::Weapons: return "Weapons";
    case Editor::StudioTab::Playground: return "Playground";
    case Editor::StudioTab::Agents: return "Agents";
    case Editor::StudioTab::Entity: return "Entity";
    default: return "Level";
    }
}

std::map<std::string, StudioWorkspace, std::less<>>& workspaceSlots() {
    static std::map<std::string, StudioWorkspace, std::less<>> s;
    return s;
}

} // namespace

void setStudioWorkspace(std::string tab, StudioWorkspace workspace) { workspaceSlots()[std::move(tab)] = std::move(workspace); }
const StudioWorkspace* studioWorkspace(std::string_view tab) {
    const auto it = workspaceSlots().find(tab);
    return it == workspaceSlots().end() ? nullptr : &it->second;
}

void studioPanel(const char* name, const std::function<void()>& body, ImGuiWindowFlags flags) {
    ImGuiWindowClass cls;
    cls.DockNodeFlagsOverrideSet = ImGuiDockNodeFlags_NoCloseButton;
    ImGui::SetNextWindowClass(&cls);
    if (ImGui::Begin(name, nullptr, flags)) body();
    ImGui::End();
}

ImGuiID studioDock(ImGuiViewport* vp, const char* id, bool& checked, const std::function<void(ImGuiID)>& build) {
    const ImGuiID dock = ImGui::DockSpaceOverViewport(ImHashStr(id), vp);
    if (!checked) {
        checked = true;
        const ImGuiDockNode* node = ImGui::DockBuilderGetNode(dock);
        if (!node || !node->IsSplitNode()) {
            ImGui::DockBuilderRemoveNode(dock);
            ImGui::DockBuilderAddNode(dock, ImGuiDockNodeFlags_DockSpace);
            ImGui::DockBuilderSetNodeSize(dock, vp->WorkSize);
            build(dock);
            ImGui::DockBuilderFinish(dock);
        }
    }
    return dock;
}

namespace {
void dockedPanel(const char* name, const std::function<void()>& body, ImGuiWindowFlags flags = 0) { studioPanel(name, body, flags); }
ImGuiID tabDock(ImGuiViewport* vp, const char* id, bool& checked, const std::function<void(ImGuiID)>& build) {
    return studioDock(vp, id, checked, build);
}
} // namespace

void Editor::setStudioTab(StudioTab tab) {
    studioTab_ = tab;
    selectTab_ = true;
    focus3D_ = false; // the 3D view's keys stay with it only on the Level tab
    setEditorSettingsEntry("studio_tab", tabName(tab));
}

namespace {
// The bar's three groups, each in its own colour: the engine core's tabs at the left, the game's in the
// centre, the misc / work-in-progress ones at the right.
struct TabGroup {
    std::vector<Editor::StudioTab> tabs;
    ImVec4 dark, light; // the group's colour on the dark themes and on the light one
};
const TabGroup kTabGroups[] = {
    {{Editor::StudioTab::Level, Editor::StudioTab::Ui, Editor::StudioTab::Effects, Editor::StudioTab::Design},
     {0.40f, 0.65f, 0.98f, 1.0f}, {0.10f, 0.33f, 0.70f, 1.0f}}, // engine core: blue
    {{Editor::StudioTab::Tables, Editor::StudioTab::Agents, Editor::StudioTab::Weapons, Editor::StudioTab::Ai},
     {0.98f, 0.70f, 0.30f, 1.0f}, {0.62f, 0.36f, 0.02f, 1.0f}}, // the game: amber
    {{Editor::StudioTab::Assets, Editor::StudioTab::Playground, Editor::StudioTab::Entity},
     {0.72f, 0.62f, 0.90f, 1.0f}, {0.42f, 0.30f, 0.62f, 1.0f}}, // misc, work in progress: violet
};
} // namespace

void Editor::studioTabBar(ImGuiViewport* vp, float height) {
    // The tabs in their own font (editor_look.h: the profile's tab font and size), in three groups
    // (kTabGroups): left, centre, right. The bar's height is measured inside it with that font (as
    // barHeight_: GetFrameHeight outside a window misses the font's size), so it reserves what it draws
    // from the next frame on.
    static float measured = 0.0f;
    constexpr float kPadY = 3.0f;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(ImGui::GetStyle().WindowPadding.x, kPadY));
    const bool open = ImGui::BeginViewportSideBar("##studio_tabs", vp, ImGuiDir_Up, std::max(height, measured), ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PopStyleVar();
    ImGui::PushFont(editorTabFont(), editorTabSize());
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(ImGui::GetFontSize() * 0.9f, ImGui::GetFontSize() * 0.25f));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, ImGui::GetFontSize() * 0.25f);
    measured = ImGui::GetFrameHeight() + kPadY * 2.0f;
    if (open) {
        const ImGuiStyle& style = ImGui::GetStyle();
        const float spacing = style.ItemSpacing.x * 0.5f;
        const float left = ImGui::GetCursorPosX(), room = ImGui::GetContentRegionAvail().x, y = ImGui::GetCursorPosY();
        const bool light = editorTheme() == 1;
        for (std::size_t g = 0; g < std::size(kTabGroups); ++g) {
            const TabGroup& group = kTabGroups[g];
            float width = 0.0f;
            for (StudioTab tab : group.tabs) width += ImGui::CalcTextSize(tabName(tab)).x + style.FramePadding.x * 2.0f + spacing;
            width -= spacing;
            // Left at the bar's start, the centre group centred, the right one against the end.
            const float x = g == 0 ? left : g == 1 ? left + (room - width) * 0.5f : left + room - width;
            ImGui::SetCursorPos(ImVec2(x, y));
            const ImVec4 c = light ? group.light : group.dark;
            bool first = true;
            for (StudioTab tab : group.tabs) {
                if (!first) ImGui::SameLine(0.0f, spacing);
                first = false;
                const bool on = tab == studioTab_;
                // The open tab filled with its group's colour; the others tinted, their label in it.
                ImGui::PushStyleColor(ImGuiCol_Button, on ? c : ImVec4(c.x, c.y, c.z, 0.14f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, on ? c : ImVec4(c.x, c.y, c.z, 0.30f));
                ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(c.x, c.y, c.z, 0.55f));
                ImGui::PushStyleColor(ImGuiCol_Text, on ? (light ? ImVec4(1, 1, 1, 1) : ImVec4(0.06f, 0.06f, 0.08f, 1.0f)) : c);
                if (ImGui::Button(tabName(tab)) && !on) setStudioTab(tab);
                ImGui::PopStyleColor(4);
            }
        }
    }
    selectTab_ = false;
    ImGui::PopStyleVar(2);
    ImGui::PopFont();
    ImGui::End();
}

// The Tables tab: the tables in the middle, the selected row as a form at the right.
void Editor::tablesWorkspace(ImGuiViewport* vp) {
    static bool checked = false;
    tabDock(vp, "studio_tables", checked, [](ImGuiID dock) {
        ImGuiID centre = dock;
        ImGuiID right = ImGui::DockBuilderSplitNode(centre, ImGuiDir_Right, 0.28f, nullptr, &centre);
        const ImGuiID below = ImGui::DockBuilderSplitNode(right, ImGuiDir_Down, 0.4f, nullptr, &right);
        ImGui::DockBuilderDockWindow("Tables###tables_sheet", centre);
        ImGui::DockBuilderDockWindow("Row###tables_row", right);
        ImGui::DockBuilderDockWindow("Tweaks###tables_tweaks", below);
    });
    dockedPanel("Tables###tables_sheet", [] { dataTablesContents(); });
    dockedPanel("Row###tables_row", [] { dataTablesRowPanel(); });
    // A layout saved before the Tweaks panel existed: it goes in with Row, as a tab.
    if (const ImGuiWindow* row = ImGui::FindWindowByName("Row###tables_row"); row && row->DockId)
        ImGui::SetNextWindowDockID(row->DockId, ImGuiCond_FirstUseEver);
    dockedPanel("Tweaks###tables_tweaks", [this] { tweaksPanel(); });
}

// The UI tab: the game's panels at the left, the one picked drawn as the game would (ui_preview.h:
// the game's UI module draws it into the window). No controls yet.
void Editor::uiWorkspace(ImGuiViewport* vp) {
    static bool checked = false;
    tabDock(vp, "studio_ui", checked, [](ImGuiID dock) {
        ImGuiID centre = dock;
        const ImGuiID left = ImGui::DockBuilderSplitNode(centre, ImGuiDir_Left, 0.2f, nullptr, &centre);
        ImGui::DockBuilderDockWindow("Panels###ui_list", left);
        ImGui::DockBuilderDockWindow("Panel###ui_view", centre);
    });
    const UiPreview* preview = uiPreview();
    dockedPanel("Panels###ui_list", [&] {
        if (!preview) return ImGui::TextDisabled("This game has no UI library (dangine_ui).");
        for (const std::string& name : preview->panels())
            if (ImGui::Selectable(name.c_str(), name == uiPanel_)) uiPanel_ = name;
    });
    dockedPanel("Panel###ui_view", [&] {
        if (!preview) return;
        if (uiPanel_.empty()) return ImGui::TextDisabled("Pick a panel at the left.");
        // The wheel zooms about the cursor, a middle drag pans, a middle double click resets both.
        static float zoom = 1.0f;
        static glm::vec2 pan{0.0f};
        static bool panning = false;
        const ImVec2 corner = ImGui::GetCursorScreenPos(), avail = ImGui::GetContentRegionAvail();
        if (ImGui::IsWindowHovered()) {
            const ImGuiIO& io = ImGui::GetIO();
            if (io.MouseWheel != 0.0f) {
                const float z = std::clamp(zoom * std::pow(1.25f, io.MouseWheel), 0.25f, 16.0f);
                // The point under the cursor stays: relative to the area's centre, it scales by z / zoom.
                const glm::vec2 m(io.MousePos.x - corner.x - avail.x * 0.5f, io.MousePos.y - corner.y - avail.y * 0.5f);
                pan = m - (m - pan) * (z / zoom);
                zoom = z;
            }
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Middle)) panning = true;
            if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Middle)) zoom = 1.0f, pan = glm::vec2(0.0f);
        }
        if (panning) {
            if (ImGui::IsMouseDown(ImGuiMouseButton_Middle)) pan += glm::vec2(ImGui::GetIO().MouseDelta.x, ImGui::GetIO().MouseDelta.y);
            else panning = false;
        }
        if (!renderer_ || !preview->draw(uiPanel_, *renderer_, {avail.x, avail.y}, zoom, pan))
            ImGui::TextDisabled("Cannot load %s.rml", uiPanel_.c_str());
    }, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
}

// A tab another library fills (studio_workspace.h): the Effects tab (the particles module's editor, when
// the game links it), the Weapons tab (the game's). Until one does, a note.
namespace {
Editor* g_workspaceEditor = nullptr; // the editor whose tab's panels are drawing (studioGameView)
} // namespace

bool studioGameView(float width, float height, bool input) {
    Editor* ed = g_workspaceEditor;
    if (!ed) return false;
    // The bar: Play / Stop, and what the panel does now.
    const bool playing = ed->gamePlaying();
    if (ImGui::Button(playing ? "Stop" : "Play")) ed->setGamePlaying(!playing), ed->setGameFocused(!playing && input);
    if (!input && ed->gameFocused()) ed->setGameFocused(false); // a preview: never the keys
    ImGui::SameLine();
    ImGui::TextDisabled("%s", !playing ? "the game stopped: Play runs it here"
                               : !input ? "playing: a preview, no input (a script drives it)"
                               : ed->gameFocused() ? "playing: the keys are the game's (Esc stops; click outside for the studio's)"
                                                   : "playing: click the game for its keys");
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const ImVec2 size(width > 0.0f ? width : avail.x, height > 0.0f ? height : avail.y);
    const ImVec2 at = ImGui::GetCursorScreenPos();
    if (!ed->gameFrame(size)) return false;
    if (!playing || !input) return true;
    // While it plays: a click in it gives the game the keys, a click elsewhere gives them back. Over it
    // the game has the mouse. ImGui is told to let go of both (it reads the window under the cursor).
    ImGui::SetCursorScreenPos(at);
    ImGui::InvisibleButton("##game_input", size); // takes the click (and the nav focus) instead of a button
    const bool hovered = ImGui::IsItemHovered();
    if (ImGui::IsItemActivated()) ed->setGameFocused(true);
    else if (!hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) ed->setGameFocused(false);
    if (hovered) ImGui::SetNextFrameWantCaptureMouse(false);
    if (ed->gameFocused()) {
        ImGui::SetNextFrameWantCaptureKeyboard(false);
        ImGui::GetWindowDrawList()->AddRect(at, ImVec2(at.x + size.x, at.y + size.y), IM_COL32(120, 220, 120, 220), 0.0f, 0, 2.0f);
    }
    return true;
}

// Only while a game runs (the studio began on its level): the game's panels read its scene and camera.
void studioLaunchTabGame() {
    if (g_workspaceEditor) g_workspaceEditor->requestTabGame();
}

bool studioTabGameRunning() { return g_workspaceEditor && g_workspaceEditor->tabGameOwner() == g_workspaceEditor->studioTabName(); }

void studioComponentsUi(Scene& bench, EntityId e, BenchInspector& inspector) {
    if (g_workspaceEditor) g_workspaceEditor->componentsUi(bench, e, &inspector);
}

bool studioGamePanel(const char* id) { return g_workspaceEditor && g_workspaceEditor->active() && g_workspaceEditor->drawGamePanel(id); }


bool Editor::gameFrame(const ImVec2& size) {
    const ImGuiIO& io = ImGui::GetIO();
    const ImVec2 min = ImGui::GetCursorScreenPos();
    const glm::vec2 fb(io.DisplayFramebufferScale.x, io.DisplayFramebufferScale.y);
    area_ = {min.x * fb.x, min.y * fb.y, std::max(size.x, 1.0f) * fb.x, std::max(size.y, 1.0f) * fb.y}; // shapes the frame
    gameShown_ = true;
    const std::uintptr_t shown = renderer_ ? renderer_->displayTexture() : 0;
    if (!shown || size.x <= 1.0f || size.y <= 1.0f) return false;
    // The frame as the window would show it: the viewport (B) and the debug target (C) over it.
    ImGui::Image(static_cast<ImTextureID>(shown), size, ImVec2(0, 1), ImVec2(1, 0));
    return true;
}

std::string Editor::studioTabName() const { return tabName(studioTab_); }

Editor::DocumentStash Editor::stashDocument() {
    DocumentStash s{std::move(doc_), std::move(saved_), std::move(undo_), std::move(redo_), std::move(savedAs_), dirty_, selected_};
    doc_ = nlohmann::ordered_json(), saved_ = nlohmann::ordered_json();
    undo_.clear(), redo_.clear(), savedAs_.clear();
    dirty_ = false, selected_ = -1;
    return s;
}

void Editor::unstashDocument(DocumentStash s) {
    doc_ = std::move(s.doc), saved_ = std::move(s.saved), undo_ = std::move(s.undo), redo_ = std::move(s.redo);
    savedAs_ = std::move(s.savedAs), dirty_ = s.dirty, selected_ = s.selected;
    ++revision_;
}

nlohmann::ordered_json Editor::DocumentStash::file() const {
    nlohmann::ordered_json d = doc;
    d.erase("_level");
    if (auto it = d.find("entities"); it != d.end() && it->is_array())
        for (auto& e : *it)
            if (e.is_object()) e.erase("_id");
    return d;
}

void Editor::filledWorkspace(ImGuiViewport* vp, const char* tab, const char* none) {
    if (const StudioWorkspace* ws = studioWorkspace(tab); ws && ws->workspace) {
        g_workspaceEditor = this;
        ws->workspace(vp, renderer_);
        g_workspaceEditor = nullptr;
        return;
    }
    static std::map<std::string, bool, std::less<>> checked;
    const std::string id = std::string("studio_none_") + tab, panel = std::string(tab) + "###none_" + tab;
    tabDock(vp, id.c_str(), checked[tab], [&panel](ImGuiID dock) { ImGui::DockBuilderDockWindow(panel.c_str(), dock); });
    dockedPanel(panel.c_str(), [none] { ImGui::TextDisabled("%s", none); });
}

// The Assets tab: the browser at the left, the view in the middle, the mixer at the right
// (asset_viewer.h; the 3D view renders in Editor::draw). Studio-only.
void Editor::assetsWorkspace(ImGuiViewport* vp) {
    static bool checked = false;
    tabDock(vp, "studio_assets", checked, [](ImGuiID dock) {
        ImGuiID centre = dock;
        const ImGuiID left = ImGui::DockBuilderSplitNode(centre, ImGuiDir_Left, 0.24f, nullptr, &centre);
        const ImGuiID right = ImGui::DockBuilderSplitNode(centre, ImGuiDir_Right, 0.26f, nullptr, &centre);
        ImGui::DockBuilderDockWindow("Assets###assets_browser", left);
        ImGui::DockBuilderDockWindow("View###assets_view", centre);
        ImGui::DockBuilderDockWindow("Mixer###assets_mixer", right);
    });
    dockedPanel("Assets###assets_browser", [&] { assetBrowserPanel(renderer_); });
    dockedPanel("View###assets_view", [&] { assetViewPanel(renderer_); }, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    dockedPanel("Mixer###assets_mixer", [] { // the mixer, what plays under it
        audioMixerPanel(false);
        ImGui::SeparatorText("Playing");
        audioVoicesPanel();
    });
}

// The Mockup tab (mockup.h): the design and its parts at the left, the view in the middle, the picked
// part at the right (the view renders in Editor::draw). Studio-only.
void Editor::mockupWorkspace(ImGuiViewport* vp) {
    static bool checked = false;
    tabDock(vp, "studio_mockup", checked, [](ImGuiID dock) {
        ImGuiID centre = dock;
        ImGuiID left = ImGui::DockBuilderSplitNode(centre, ImGuiDir_Left, 0.24f, nullptr, &centre);
        ImGuiID right = ImGui::DockBuilderSplitNode(centre, ImGuiDir_Right, 0.26f, nullptr, &centre);
        const ImGuiID below = ImGui::DockBuilderSplitNode(left, ImGuiDir_Down, 0.3f, nullptr, &left);
        ImGui::DockBuilderDockWindow("Design###mockup_design", left);
        ImGui::DockBuilderDockWindow("Quick load###mockup_designs", below);
        ImGui::DockBuilderDockWindow("View###mockup_view", centre);
        const ImGuiID refs = ImGui::DockBuilderSplitNode(right, ImGuiDir_Down, 0.45f, nullptr, &right);
        ImGui::DockBuilderDockWindow("Part###mockup_part", right);
        ImGui::DockBuilderDockWindow("References###mockup_refs", refs);
    });
    dockedPanel("Design###mockup_design", [] { mockupDesignPanel(); });
    // A layout saved before Quick load existed: it goes in with Design, as a tab.
    if (const ImGuiWindow* design = ImGui::FindWindowByName("Design###mockup_design"); design && design->DockId)
        ImGui::SetNextWindowDockID(design->DockId, ImGuiCond_FirstUseEver);
    dockedPanel("Quick load###mockup_designs", [] { mockupDesignsPanel(); });
    dockedPanel("View###mockup_view", [this] { mockupViewPanel(renderer_); }, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    dockedPanel("Part###mockup_part", [this] { mockupPartPanel(hasScene() ? &scene() : nullptr); });
    // A layout saved before References existed: it goes in with Part, as a tab.
    if (const ImGuiWindow* part = ImGui::FindWindowByName("Part###mockup_part"); part && part->DockId)
        ImGui::SetNextWindowDockID(part->DockId, ImGuiCond_FirstUseEver);
    dockedPanel("References###mockup_refs", [this] { mockupReferencesPanel(hasScene() ? &scene() : nullptr); });
}

// The Brain tab (docs/design/BRAIN_EDITOR.md): the agents at the left, the tracked one's tree in the
// middle with the timeline below, what it knew and its tuning at the right (brain_view.h).
void Editor::brainWorkspace(ImGuiViewport* vp) {
    static bool checked = false;
    tabDock(vp, "studio_brain", checked, [](ImGuiID dock) {
        ImGuiID centre = dock;
        const ImGuiID left = ImGui::DockBuilderSplitNode(centre, ImGuiDir_Left, 0.2f, nullptr, &centre);
        ImGuiID right = ImGui::DockBuilderSplitNode(centre, ImGuiDir_Right, 0.3f, nullptr, &centre);
        const ImGuiID below = ImGui::DockBuilderSplitNode(centre, ImGuiDir_Down, 0.2f, nullptr, &centre);
        const ImGuiID tuning = ImGui::DockBuilderSplitNode(right, ImGuiDir_Down, 0.4f, nullptr, &right);
        ImGui::DockBuilderDockWindow("Agents###brain_agents", left);
        ImGui::DockBuilderDockWindow("Tree###brain_tree", centre);
        ImGui::DockBuilderDockWindow("Timeline###brain_timeline", below);
        ImGui::DockBuilderDockWindow("Knowledge###brain_knowledge", right);
        ImGui::DockBuilderDockWindow("Tuning###brain_tuning", tuning);
    });
    Scene* scene = hasScene() ? &this->scene() : nullptr;
    dockedPanel("Agents###brain_agents", [&] { brainAgentsPanel(scene); });
    dockedPanel("Tree###brain_tree", [&] { brainTreePanel(scene, true); }, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    dockedPanel("Knowledge###brain_knowledge", [&] { brainKnowledgePanel(scene); });
    dockedPanel("Tuning###brain_tuning", [&] { brainTuningPanel(scene); });
    const bool canRun = sim_ == SimState::Paused && scene;
    if (!canRun) brainRun_ = brainStep_ = false;
    bool step = false;
    dockedPanel("Timeline###brain_timeline", [&] { brainTimelinePanel(brainRun_, step, canRun); }, ImGuiWindowFlags_NoScrollbar);
    if (step) {
        brainStep_ = true;
        stepFrom_ = brainRecords().empty() ? 0 : brainRecords().back().index;
        stepFrames_ = 0;
    }
    if (brainRun_ || brainStep_) editor::keepFramesComing(); // the game moves: no idling
}

bool Editor::brainSimulates() {
    if (!active_ || !studio_ || studioTab_ != StudioTab::Ai || sim_ != SimState::Paused) return brainRun_ = brainStep_ = false;
    if (brainStep_) { // until the tracked agent thinks once more (or 10 s of frames: it may never)
        const std::uint64_t last = brainRecords().empty() ? 0 : brainRecords().back().index;
        if (last != stepFrom_ || ++stepFrames_ > 600 || trackedBrain() == kNoEntity) brainStep_ = false;
    }
    return brainRun_ || brainStep_;
}

EntityId Editor::selectedLive() const {
    if (treeEntity_ != kNoEntity) return treeEntity_;
    return blockSel_ || selected_ < 0 ? kNoEntity : entityFor(selected_);
}

} // namespace dangine
