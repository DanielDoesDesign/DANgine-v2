#include "editor/squadfare_editor.h"
#include "editor/tile_view.h"

#include <dangine/editor/editor.h>
#include <dangine/files.h>

#include <imgui.h>

namespace squadfare {

dangine::EditorLayer editorLayer() {
    dangine::setSourceAssets(SQUADFARE_SOURCE_ASSETS); // saved levels survive the next build's asset copy
    dangine::EditorLayer layer;
    // The 3D viewport looks as the game does: the locked iso camera (pan, zoom); the fly key flies.
    layer.studioView = dangine::EditorViewMode::Iso;
    layer.pixelView = true; // the studio's iso view drawn through the pixel camera, as in play
    layer.addSettings = [] {
        // The quick edit window's View: the pixel camera's zoom (the wheel's) and its pixel density
        // (the source's t_up / t_down: the same picture in chunkier or finer texels).
        using K = dangine::EditorSetting::Kind;
        dangine::addEditorViewControl({"pc_zoom", "Zoom", K::Float, -2.0f, 2.0f, "%.2f",
                                       "The pixel camera's zoom level (the wheel): more lines show more world."});
        dangine::addEditorViewControl({"pc_res_scale", "Pixel density", K::Float, 0.25f, 2.0f, "%.2f",
                                       "The internal resolution over the same view: below 1 chunkier texels, above 1 finer."});
        // The mobs' flow field (ff_debug): arrows round the view's centre, closed tiles, targets.
        dangine::addEditorViewControl({"ff_debug", "Flow field", K::Toggle, 0.0f, 1.0f, "%.0f",
                                       "The mobs' flow field: arrows (green near the target, red far), closed tiles, targets."});
    };
    addTileView(layer); // View > Tile mesh, Chunk outlines; the hovered tile (editor/tile_view.h)
    // Quick Edit (F4): the game camera on the editor's rig, the cursor's tools, and three floating
    // windows over the whole picture (the scene keeps the window; nothing resizes).
    layer.quickEdit.camera = true;
    layer.quickEdit.picking = true;
    layer.quickEdit.windows = [](dangine::Editor& ed) {
        const ImGuiIO& io = ImGui::GetIO();
        const float em = ImGui::GetFontSize(), top = ImGui::GetFrameHeight() * 2.5f; // under the menu bars
        const auto window = [&](const char* name, ImVec2 at, ImVec2 size, void (dangine::Editor::*panel)()) {
            ImGui::SetNextWindowPos(at, ImGuiCond_FirstUseEver);
            ImGui::SetNextWindowSize(size, ImGuiCond_FirstUseEver);
            if (ImGui::Begin(name, nullptr, ImGuiWindowFlags_NoDocking)) (ed.*panel)();
            ImGui::End();
        };
        window("Tools", {em, top}, {em * 18.0f, io.DisplaySize.y * 0.55f}, &dangine::Editor::toolsPanel);
        window("View", {em, top + io.DisplaySize.y * 0.55f + em}, {em * 18.0f, em * 12.0f}, &dangine::Editor::viewPanel);
        window("Properties", {io.DisplaySize.x - em * 21.0f, top}, {em * 20.0f, io.DisplaySize.y * 0.6f}, &dangine::Editor::propertiesPanel);
    };
    return layer;
}

} // namespace squadfare
