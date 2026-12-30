#pragma once
// D1, the editor overlay (docs/design/RENDER_PIPELINE.md, group D). FIXED: meshes and wires in world
// space, nothing else: gizmos, the level's wireframe, chunk, area and tile outlines.
//
// They go into the editor target (D): a texture of its own at the picture's size, shown over the
// viewport (B) and the debug target (C) where the editor shows its view (the studio's 3D view, the
// game window in Quick Edit). Never into B, so a capture of the game's picture holds none of it.
//
// Only the editor library exports this folder (DANgine::editor), so the engine's editor and a game's
// editor layer (game/<name>/src/editor/) can draw here, and a game cannot. A new kind of editor drawing
// is a decision for the user: do not add a third call here to make something fit.
//
//   EditorOverlay::mesh(r, handleMesh, model, {1, 0.8f, 0.2f, 1});   // a gizmo handle
//   EditorOverlay::wire(r, levelMesh, glm::mat4(1.0f), white, edges); // the level's outline
//   EditorOverlay::textured(r, part, texture, model, {0.4f, 1, 0.5f, 0.6f}); // a ghost of a model (allowed 2026-12-30)
#include <dangine/renderer.h>

namespace dangine {

class EditorOverlay {
public:
    // A solid mesh (a gizmo's arrow, ring or handle, a translucent box) at the window's full resolution.
    // It uses the camera current when queued (setCamera), mapped to where the frame lies in the picture,
    // so it lines up with the world. Depth tested only among the overlay's own items (always on top of
    // the world); colour x vertex colour x (ambient + a light fixed to the viewer); opaque ones
    // (color.a >= 1) first, then translucent ones far to near. Queue during the frame's render; cleared
    // each frame. Ignored inside a sub-viewport.
    static void mesh(Renderer& r, MeshHandle mesh, const glm::mat4& model, const glm::vec4& color) {
        r.editorMesh(mesh, model, color);
    }
    // `mesh` with its texture (a model's part as it looks: the Place tool's ghost), lit and sorted as mesh;
    // colour x texture x vertex colour.
    static void textured(Renderer& r, MeshHandle mesh, TextureHandle texture, const glm::mat4& model, const glm::vec4& color) {
        r.editorMeshTextured(mesh, texture, model, color);
    }
    // A mesh's triangle edges as thin full-resolution lines in a flat colour, drawn before the meshes.
    // Edges behind other queued wire meshes stay hidden (depth tested against all of them). `edges` (a
    // line mesh, MeshData::lines): drawn instead of the triangle edges. color.a == 0: no lines, the
    // surface only hides what is behind it.
    static void wire(Renderer& r, MeshHandle mesh, const glm::mat4& model, const glm::vec4& color, MeshHandle edges = 0) {
        r.editorWire(mesh, model, color, edges);
    }
};

} // namespace dangine
