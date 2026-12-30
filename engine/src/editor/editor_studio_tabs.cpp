// The studio's tabs along the top (docs/design/STUDIO.md): Level (the level editor), Tables (the data
// tables, full screen), UI (the game's RmlUi panels) and Effects (particle effects, from the particles
// module's editor through studio_workspace.h). Each tab is a workspace: its own dock space,
// so each keeps its own layout in the one ImGui file. The tabs and the Tables and UI workspaces are the
// same for every game; only the Level tab's contents come from the game (its panels, tools, prefabs).
#include <dangine/editor/editor.h>
#include <dangine/editor/asset_viewer.h>
#include <dangine/editor/audio_player.h>
#include <dangine/editor/brain_view.h>
#include <dangine/editor/frames.h>
#include <dangine/ai/brain_trace.h>
#include <dangine/editor/data_tables_window.h>
#include <dangine/editor/studio_workspace.h>
#include <dangine/ui_preview.h>

#include <imgui.h>
#include <imgui_internal.h> // DockBuilder, BeginViewportSideBar

#include <algorithm>
#include <cmath>
#include <functional>
#include <optional>

namespace dangine {

namespace {

const char* tabName(Editor::StudioTab tab) {
    switch (tab) {
    case Editor::StudioTab::Tables: return "Tables";
    case Editor::StudioTab::Ui: return "UI";
    case Editor::StudioTab::Effects: return "Effects";
    case Editor::StudioTab::Audio: return "Audio";
    case Editor::StudioTab::Assets: return "Assets";
    case Editor::StudioTab::Brain: return "Brain";
    default: return "Level";
    }
}

std::optional<StudioEffects>& effectsSlot() {
    static std::optional<StudioEffects> s;
    return s;
}

} // namespace

void setStudioEffects(StudioEffects effects) { effectsSlot() = std::move(effects); }
const StudioEffects* studioEffects() { return effectsSlot() ? &*effectsSlot() : nullptr; }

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

void Editor::studioTabBar(ImGuiViewport* vp, float height) {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(ImGui::GetStyle().WindowPadding.x, 2.0f));
    const bool open = ImGui::BeginViewportSideBar("##studio_tabs", vp, ImGuiDir_Up, height, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PopStyleVar();
    if (open && ImGui::BeginTabBar("##studio_tabbar", ImGuiTabBarFlags_NoTooltip)) {
        for (StudioTab tab : {StudioTab::Level, StudioTab::Tables, StudioTab::Ui, StudioTab::Effects, StudioTab::Audio, StudioTab::Assets, StudioTab::Brain}) {
            const ImGuiTabItemFlags flags = selectTab_ && tab == studioTab_ ? ImGuiTabItemFlags_SetSelected : 0;
            if (ImGui::BeginTabItem(tabName(tab), nullptr, flags)) {
                if (!selectTab_ && tab != studioTab_) setStudioTab(tab), selectTab_ = false; // a click
                ImGui::EndTabItem();
            }
        }
        selectTab_ = false;
        ImGui::EndTabBar();
    }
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

// The Effects tab: the particles module's editor (studio_workspace.h), when the game links it.
void Editor::effectsWorkspace(ImGuiViewport* vp) {
    if (const StudioEffects* fx = studioEffects(); fx && fx->workspace) return fx->workspace(vp, renderer_);
    static bool checked = false;
    tabDock(vp, "studio_effects", checked, [](ImGuiID dock) { ImGui::DockBuilderDockWindow("Effects###fx_none", dock); });
    dockedPanel("Effects###fx_none", [] { ImGui::TextDisabled("This game has no particle effects editor (dangine_particles_editor)."); });
}

// The Audio tab: the library at the left, the player and the mixer in the middle, the voices below
// (audio_player.h; the same player is Quick Edit's Audio player panel).
void Editor::audioWorkspace(ImGuiViewport* vp) {
    static bool checked = false;
    tabDock(vp, "studio_audio", checked, [](ImGuiID dock) {
        ImGuiID centre = dock;
        const ImGuiID left = ImGui::DockBuilderSplitNode(centre, ImGuiDir_Left, 0.38f, nullptr, &centre);
        const ImGuiID below = ImGui::DockBuilderSplitNode(centre, ImGuiDir_Down, 0.45f, nullptr, &centre);
        const ImGuiID right = ImGui::DockBuilderSplitNode(centre, ImGuiDir_Right, 0.45f, nullptr, &centre);
        ImGui::DockBuilderDockWindow("Library###audio_library", left);
        ImGui::DockBuilderDockWindow("Player###audio_player", centre);
        ImGui::DockBuilderDockWindow("Mixer###audio_mixer", right);
        ImGui::DockBuilderDockWindow("Playing###audio_voices", below);
    });
    dockedPanel("Library###audio_library", [] { audioLibraryPanel(); });
    dockedPanel("Player###audio_player", [] { audioPlayerPanel(false); });
    dockedPanel("Mixer###audio_mixer", [] { audioMixerPanel(false); });
    dockedPanel("Playing###audio_voices", [] { audioVoicesPanel(); });
}

// The Assets tab: the browser at the left, the view in the middle, the info at the right
// (asset_viewer.h; the 3D view renders in Editor::draw). Studio-only.
void Editor::assetsWorkspace(ImGuiViewport* vp) {
    static bool checked = false;
    tabDock(vp, "studio_assets", checked, [](ImGuiID dock) {
        ImGuiID centre = dock;
        const ImGuiID left = ImGui::DockBuilderSplitNode(centre, ImGuiDir_Left, 0.24f, nullptr, &centre);
        const ImGuiID right = ImGui::DockBuilderSplitNode(centre, ImGuiDir_Right, 0.26f, nullptr, &centre);
        ImGui::DockBuilderDockWindow("Assets###assets_browser", left);
        ImGui::DockBuilderDockWindow("View###assets_view", centre);
        ImGui::DockBuilderDockWindow("Info###assets_info", right);
    });
    Scene* scene = hasScene() ? &this->scene() : nullptr;
    dockedPanel("Assets###assets_browser", [&] { assetBrowserPanel(scene, renderer_); });
    dockedPanel("View###assets_view", [&] { assetViewPanel(scene, renderer_); }, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    dockedPanel("Info###assets_info", [] { assetInfoPanel(); });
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
    if (!active_ || !studio_ || studioTab_ != StudioTab::Brain || sim_ != SimState::Paused) return brainRun_ = brainStep_ = false;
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
