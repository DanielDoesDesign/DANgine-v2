#pragma once
// The edges of a triangle mesh that show its shape: where the surface ends (an edge used by one
// triangle) or folds (its triangles meet at more than `creaseDeg`). The diagonals that split flat
// faces into triangles are left out. Vertices are welded by position (meshes repeat them per face
// for normals and UVs). Returns a line mesh (MeshData::lines), e.g. for EditorOverlay::wire or Renderer::drawDebugWire.
#include <dangine/renderer.h>

namespace dangine {

// Boundary and crease edges of `triangles` as a line mesh.
MeshData featureEdges(const MeshData& triangles, float creaseDeg = 20.0f);

} // namespace dangine
