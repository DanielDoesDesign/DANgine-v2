#include "editor/squadfare_editor.h"
#include <dangine/particles/effects_editor.h>
#include "editor/spawner_panel.h"
#include "editor/place_panel.h"
#include "editor/tile_editor.h"
#include "editor/tile_view.h"
#include "editor/weapons_tab.h"
#include "editor/agents_tab.h"
#include "editor/bench_prefabs.h"
#include "editor/game_preview.h"
#include "editor/playground_tab.h"
#include "editor/zoom_settings.h"

#include <dangine/editor/editor.h>
#include <dangine/files.h>


namespace squadfare {

dangine::EditorLayer editorLayer() {
    dangine::setSourceAssets(SQUADFARE_SOURCE_ASSETS); // saved levels survive the next build's asset copy
    dangine::particles::registerEffectsEditor(); // the studio's Effects tab
    registerWeaponsTab();                        // the studio's Weapons tab (its game panels)
    registerAgentsTab();                         // the studio's Agents tab: the player and mobs previewed in the game
    registerPlaygroundTab();                     // the studio's Playground tab: the game in its own level (test_box)
    registerBenchPrefabs();                      // what the studio's Entity tab can build: buildings, props, agents, guns...
    dangine::EditorLayer layer;
    // The 3D viewport looks as the game does: the locked iso camera (pan, zoom); the fly key flies.
    layer.studioView = dangine::EditorViewMode::Iso;
    layer.pixelView = true; // the studio's iso view drawn through the pixel camera, as in play
    layer.modules |= dangine::edmod::Thumbnails; // pictures in the Place panels (else a list of names)
    layer.addSettings = [] {
        // The View panel: under the zoom section (editor/zoom_settings.h), the pixel density (the
        // source's t_up / t_down: the same picture in chunkier or finer texels).
        using K = dangine::EditorSetting::Kind;
        dangine::addEditorViewControl({"pc_res_scale", "Pixel density", K::Float, 0.25f, 2.0f, "%.2f",
                                       "The internal resolution over the same view: below 1 chunkier texels, above 1 finer."});
        dangine::addEditorViewControl({"sf_overlay_zoom", "Overlays scale with zoom", K::Toggle, 0.0f, 1.0f, "%.0f",
                                       "Health bars, prompts, damage numbers and the tracker's bubble grow and shrink with the zoom, text too; off: their zoom-0 size."});
        dangine::addEditorViewControl({"sf_building_menu_sharp", "Building menu sharp text", K::Toggle, 0.0f, 1.0f, "%.0f",
                                       "The quick menus over buildings drawn at the window's resolution; off: at world texels like the other overlays."});
        // The mobs' flow field (ff_debug): arrows round the view's centre, closed tiles, targets.
        // The aim's two gizmos (agents/weapon/aim_controller.h).
        dangine::addEditorViewControl({"sf_aim_debug", "Aim gizmo (iso)", K::Toggle, 0.0f, 1.0f, "%.0f",
                                       "The aim's iso compensation: the corrected plane's circle and directions, the aim line, the target (magenta)."});
        dangine::addEditorViewControl({"sf_aim_predict", "Projectile arc", K::Toggle, 0.0f, 1.0f, "%.0f",
                                       "Where the gun in hand's shot would go: the arc with its bounces and hits, the explosion's reach; the laser's beam, the shotgun's cone, the repair gun's target (orange)."});
        dangine::addEditorViewControl({"sf_auto_zoom", "Auto zoom", K::Toggle, 0.0f, 1.0f, "%.0f",
                                       "In play the camera pulls back with the player's speed and keeps the aim spot in frame (a gun with a long aim radius zooms out further); the zoom keys still set the zoom underneath."});
        dangine::addEditorViewControl({"ff_debug", "Flow field", K::Toggle, 0.0f, 1.0f, "%.0f",
                                       "The mobs' flow field: arrows (green near the target, red far), closed tiles, targets."});
    };
    addTileView(layer); // View > Tile mesh, Chunk outlines; the hovered tile (editor/tile_view.h)
    addTileEditor(layer); // painting tiles: presets, heights, textures, colours (editor/tile_editor.h)
    // Quick Edit (Tab): the game camera on the editor's rig and the cursor's tools, and two panels of
    // its own (the studio's too): View (free rotation, the zoom and the play camera's settings, then the view controls
    // above and editor/tile_view.h's, which hold in play) and Tile (the tile under the cursor).
    layer.quickEdit.camera = true;
    layer.quickEdit.picking = true;
    layer.quickEdit.panels = {{"game_view", "View", [](dangine::Editor& ed) {
                                    ed.cameraControls(); // free rotation (the engine's, for the game's camera)
                                    zoomSettingsUi(ed);
                                    ed.viewControls();
                                }},
                              {"game_tile", "Tile", [](dangine::Editor& ed) { ed.gameToolControls(); }}};
    addSpawnerPanel(layer); // a spawner's settings under its params; Quick Edit's Spawner panel beside it
    addPlacePanel(layer);   // the game's prefabs as thumbnails, with the team preset (editor/place_panel.h)
    return layer;
}

} // namespace squadfare
