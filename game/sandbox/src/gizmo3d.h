#pragma once
// The level editor's in-game 3D gizmo: unit meshes for its handles and the maths to pick and
// drag them. Pure code (no GL, no editor state), so it is unit tested.
//
// Conventions: every mesh is built along +Y (arrows, scale handles) or in the XZ plane (the
// ring), in unit size; place it with axisTransform (a rotation plus a uniform scale, so normals
// only need normalising). Meshes are closed, counter-clockwise from outside, outward unit
// normals, white vertex colour (tint with the draw colour).
#include <dangine/renderer.h>

#include <glm/glm.hpp>

#include <optional>

namespace gizmo3d {

enum class Mode { Move, Rotate, Scale };

// An arrow along +Y from 0 to 1: shaft radius 0.025 up to 0.8, cone 0.8..1 radius 0.07.
dangine::MeshData arrowMesh();
// A scale handle along +Y: shaft radius 0.025 up to 0.86, a cube of side 0.12 centred at 0.92.
dangine::MeshData scaleHandleMesh();
// A ring in the XZ plane around the origin: torus of radius 1, tube radius 0.02, 48 segments.
dangine::MeshData ringMesh();
// A unit box, -0.5..0.5 on every axis (centre handle: scale by 0.1; highlight/ghost boxes).
dangine::MeshData cubeMesh();

// The model matrix that turns +Y into `axis` (need not be unit), scaled uniformly by `length`,
// translated to `origin`. Proper rotation (no mirroring), so winding is preserved.
glm::mat4 axisTransform(const glm::vec3& origin, const glm::vec3& axis, float length);

// World length that covers `fraction` of the screen height at the anchor's distance, so the
// gizmo looks the same size at any distance. fovY in radians.
float screenConstantLength(const glm::vec3& eye, const glm::vec3& anchor, float fovY, float fraction = 0.16f);

// Handle ids for pick().
inline constexpr int kNone = -1;
inline constexpr int kRing = 3; // 0, 1, 2 = axes[0..2]

struct Handles {
    glm::vec3 origin{0.0f};
    glm::vec3 axes[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}; // unit directions
    bool axisOn[3] = {true, true, true};
    float length = 1.0f; // world length of an axis handle, and the ring's radius
    Mode mode = Mode::Move;
};

// The handle under a ray (rayDir need not be unit), or kNone. Move/Scale pick the enabled axes:
// the ray passes within `radius` (world units, e.g. 0.08 * length) of the segment
// origin..origin + axis * length. Rotate picks the ring: the ray hits the plane y = origin.y
// within `radius` of the circle of radius `length`. Overlaps: the hit nearest along the ray wins.
int pick(const Handles& h, const glm::vec3& rayOrigin, const glm::vec3& rayDir, float radius);

// The parameter t (world units when `axis` is unit) along the line origin + t * axis of its
// closest point to the ray. Drag delta = axisParam(now) - axisParam(at grab). nullopt when the
// ray is (nearly) parallel to the axis: keep the last value.
std::optional<float> axisParam(const glm::vec3& origin, const glm::vec3& axis, const glm::vec3& rayOrigin,
                               const glm::vec3& rayDir);

// The angle atan2(z, x) (radians, -pi..pi) around `origin` where the ray hits the plane
// y = origin.y. nullopt when the ray is parallel to the plane or the hit is behind it.
// Note: atan2(z, x) grows from +X towards +Z, which is a clockwise turn seen from above (+Y).
std::optional<float> ringAngle(const glm::vec3& origin, const glm::vec3& rayOrigin, const glm::vec3& rayDir);

} // namespace gizmo3d
