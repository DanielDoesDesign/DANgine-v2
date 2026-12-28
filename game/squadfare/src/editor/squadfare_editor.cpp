#include "editor/squadfare_editor.h"
#include "editor/spawner_panel.h"
#include "editor/tile_editor.h"
#include "editor/tile_view.h"
#include "editor/zoom_settings.h"

#include <dangine/editor/editor.h>
#include <dangine/files.h>


namespace squadfare {

dangine::EditorLayer editorLayer() {
    dangine::setSourceAssets(SQUADFARE_SOURCE_ASSETS); // saved levels survive the next build's asset copy
    dangine::EditorLayer layer;
    // The 3D viewport looks as the game does: the locked iso camera (pan, zoom); the fly key flies.
    layer.studioView = dangine::EditorViewMode::Iso;
    layer.pixelView = true; // the studio's iso view drawn through the pixel camera, as in play
    layer.addSettings = [] {
        // The View panel: under the zoom section (editor/zoom_settings.h), the pixel density (the
        // source's t_up / t_down: the same picture in chunkier or finer texels).
        using K = dangine::EditorSetting::Kind;
        dangine::addEditorViewControl({"pc_res_scale", "Pixel density", K::Float, 0.25f, 2.0f, "%.2f",
                                       "The internal resolution over the same view: below 1 chunkier texels, above 1 finer."});
        // The mobs' flow field (ff_debug): arrows round the view's centre, closed tiles, targets.
        dangine::addEditorViewControl({"ff_debug", "Flow field", K::Toggle, 0.0f, 1.0f, "%.0f",
                                       "The mobs' flow field: arrows (green near the target, red far), closed tiles, targets."});
    };
    addTileView(layer); // View > Tile mesh, Chunk outlines; the hovered tile (editor/tile_view.h)
    addTileEditor(layer); // painting tiles: presets, heights, textures, colours (editor/tile_editor.h)
    // Quick Edit (F4): the game camera on the editor's rig and the cursor's tools, and two panels of
    // its own (the studio's too): View (the zoom and the play camera's settings, then the view controls
    // above and editor/tile_view.h's, which hold in play) and Tile (the tile under the cursor).
    layer.quickEdit.camera = true;
    layer.quickEdit.picking = true;
    layer.quickEdit.panels = {{"game_view", "View", [](dangine::Editor& ed) {
                                    zoomSettingsUi(ed);
                                    ed.viewControls();
                                }},
                              {"game_tile", "Tile", [](dangine::Editor& ed) { ed.gameToolControls(); }}};
    addSpawnerPanel(layer); // a spawner's settings under its params; Quick Edit's Spawner panel beside it
    return layer;
}

} // namespace squadfare
