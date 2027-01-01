#pragma once
// 3D primitives (docs/engine/primitives.md): the mesh data of simple shapes, centred on the origin,
// with outward normals and counter-clockwise front faces. Pure math, plus draw3D: it uploads one
// and gives the Draw3D component (components.h) that draws it on a scene node, its bounds the
// editor's hitbox.
//
//   reg.add<Draw3D>(e, prim::draw3D(renderer, prim::cylinder(0.25f, 0.25f, 1.0f), {0.8f, 0.2f, 0.2f}));
//
// The parameters are Godot's (BoxMesh, SphereMesh, CapsuleMesh, CylinderMesh, PrismMesh), with their
// defaults, so a shape in a .tscn reads across as it is.
#include <dangine/components.h>
#include <dangine/renderer.h>

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

namespace dangine::prim {

MeshData box(const glm::vec3& size = glm::vec3(1.0f));
// `height` may differ from 2 * radius: an ellipsoid. A hemisphere stands on its flat base at y 0, up
// to `height` (Godot's is_hemisphere).
MeshData sphere(float radius = 0.5f, float height = 1.0f, int segments = 16, int rings = 8, bool hemisphere = false);
// `height` end to end, caps included.
MeshData capsule(float radius = 0.5f, float height = 2.0f, int segments = 16, int rings = 8);
// A cone when one radius is 0.
MeshData cylinder(float topRadius = 0.5f, float bottomRadius = 0.5f, float height = 2.0f, int segments = 16);
// A cylinder with a middle band: from `bottomRadius` up to `middleRadius` at `middleAt` of the height
// (0 the bottom, 1 the top), then to `topRadius`. Each half is its own slope, so the band is a hard edge:
// both ends pinched leave the middle wide (a diamond, a barrel); a narrow band is a waist.
MeshData bandedCylinder(float topRadius = 0.5f, float middleRadius = 0.5f, float bottomRadius = 0.5f, float height = 2.0f,
                        float middleAt = 0.5f, int segments = 16);
// A triangle across x / y (its top at leftToRight of the width) run along z.
MeshData prism(const glm::vec3& size = glm::vec3(1.0f), float leftToRight = 0.5f);

// The same triangles with flat shading: each its own three corners and its face's normal, so a
// low-segment shape reads as cut facets (a crystal: sphere(r, h, 6, 2) faceted, a bipyramid).
MeshData faceted(const MeshData& mesh);

// The mesh moved by `m` (positions; normals by its inverse transpose, normalised).
MeshData transformed(const MeshData& mesh, const glm::mat4& m);

// Uploads `mesh` (a fixed light from above baked into its vertex colours, times the colours it has:
// white unless set, as a design's parts) and returns the component that draws it in `colour`, its
// bounds filled in.
Draw3D draw3D(Renderer& renderer, const MeshData& mesh, const glm::vec3& colour = glm::vec3(1.0f));

} // namespace dangine::prim
