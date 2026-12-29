#pragma once
// The studio's Assets tab (docs/editor/editor.md, "The studio's tabs"): a viewer for the game's 2D and
// 3D assets. Studio-only.
//   - Browser: the images, the sprite sheets (a .json naming its image and cell size, as dangine_sprites8
//     reads) and the models (OBJ with their MTL textures, MagicaVoxel .vox) under assets/, a filter,
//     thumbnails for the 2D ones.
//   - View: a 2D asset at a zoom over a checkerboard, its pixel grid, a sheet's cells, a clip played
//     with its pivot; a model rendered offscreen (a sub-viewport: Renderer::beginSubViewport) with its textures, orbited
//     by dragging, the wheel zooming, a wireframe toggle and a turntable.
//   - Info: what the file is (size, cells and clips, parts, bounds, textures).
#include <string>

namespace dangine {

struct Scene;
class Renderer;

void assetBrowserPanel(Scene* scene, Renderer* r);
void assetViewPanel(Scene* scene, Renderer* r);
void assetInfoPanel();
// The 3D view's offscreen render, during the frame's render (Editor::draw) while the tab shows.
void assetViewerRender(Scene& scene, Renderer& r);
// ed_asset [name]: pick an asset (MCP) and describe the view.
void registerAssetViewerCommands();

} // namespace dangine
