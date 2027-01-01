#include "editor/playground_tab.h"

#include "editor/game_preview.h"

#include <dangine/editor/studio_workspace.h>

#include <imgui.h>
#include <imgui_internal.h>

#include <string>

namespace squadfare {

using namespace dangine;

namespace {

constexpr const char* kKey = "playground"; // its settings in editor_settings.json (game_preview.h)

void workspace(ImGuiViewport* vp, Renderer*) {
    static bool checked = false;
    studioDock(vp, "studio_playground2", checked, [](ImGuiID dock) {
        ImGuiID centre = dock;
        const ImGuiID right = ImGui::DockBuilderSplitNode(centre, ImGuiDir_Right, 0.24f, nullptr, &centre);
        ImGuiID below = 0;
        const ImGuiID above = ImGui::DockBuilderSplitNode(right, ImGuiDir_Up, 0.6f, nullptr, &below);
        ImGui::DockBuilderDockWindow("Game###pg_game", centre);
        ImGui::DockBuilderDockWindow("View###pg_view", above);      // the game's existing View panel
        ImGui::DockBuilderDockWindow("Playground###pg_own", below); // the tab's own
    });
    studioPanel("Game###pg_game", [] { previewGamePanel(kKey); }, kPreviewFlags);
    studioPanel("View###pg_view", [] {
        if (!studioGamePanel("game_view")) ImGui::TextDisabled("(the game's View panel, while its game runs)");
    });
    studioPanel("Playground###pg_own", [] { previewSettings(kKey); });
}

} // namespace

void registerPlaygroundTab() {
    setStudioWorkspace("Playground", {.workspace = workspace,
                                      .hint = std::string("Playground: the game running in its own level (") + previewLevel() +
                                              "); the Level tab brings your level back",
                                      .describe = [] { return previewDescribe(kKey); },
                                      .game = previewStudioGame(kKey)});
}

} // namespace squadfare
