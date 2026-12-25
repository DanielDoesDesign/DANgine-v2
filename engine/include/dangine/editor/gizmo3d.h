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

namespace dangine {

namespace gizmo3d {

enum class Mode { Move, Rotate, Scale };

// An arrow along +Y from 0 to 1: shaft radius 0.025 up to 0.8, cone 0.8..1 radius 0.07.
MeshData arrowMesh();
// A scale handle along +Y: shaft radius 0.025 up to 0.86, a cube of side 0.12 centred at 0.92.
MeshData scaleHandleMesh();
// A ring in the XZ plane around the origin: torus of radius 1, tube radius 0.02, 48 segments.
MeshData ringMesh();
// A unit box, -0.5..0.5 on every axis (centre handle: scale by 0.1; highlight/ghost boxes).
MeshData cubeMesh();

// The model matrix that turns +Y into `axis` (need not be unit), scaled uniformly by `length`,
// translated to `origin`. Proper rotation (no mirroring), so winding is preserved.
glm::mat4 axisTransform(const glm::vec3& origin, const glm::vec3& axis, float length);

// World length that covers `fraction` of the screen height at the anchor's distance, so the
// gizmo looks the same size at any distance. fovY in radians.
float screenConstantLength(const glm::vec3& eye, const glm::vec3& anchor, float fovY, float fraction = 0.16f);

// Handle ids for pick().
inline constexpr int kNone = -1;
inline constexpr int kRing = 3; // 0, 1, 2 = axes[0..2]
// Move mode's plane handles: kPlane + n is the square between the two axes other than n (its
// normal is axes[n]): kPlane + 1 moves across the floor (X and Z) at the same height.
inline constexpr int kPlane = 4;
inline constexpr float kPlaneNear = 0.2f, kPlaneFar = 0.42f; // the square, as parts of the length along each axis
// Rotate mode's rings: ringHandle(i) turns about ringAxes[i]. Ring 1 (yaw) is kRing; 0 (pitch)
// and 2 (roll) are the full gizmo's. Handle ids: 0-2 axes, 3 yaw ring, 4-6 planes, 7 pitch, 8 roll.
inline constexpr int kRingPitch = 7, kRingRoll = 8;
constexpr int ringHandle(int i) { return i == 1 ? kRing : i == 0 ? kRingPitch : kRingRoll; }
constexpr int ringIndex(int handle) { return handle == kRing ? 1 : handle == kRingPitch ? 0 : handle == kRingRoll ? 2 : -1; }

struct Handles {
    glm::vec3 origin{0.0f};
    glm::vec3 axes[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}; // unit directions
    bool axisOn[3] = {true, true, true};
    float length = 1.0f; // world length of an axis handle, and the ring's radius
    Mode mode = Mode::Move;
    glm::vec3 ringAxes[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}; // what each ring turns about (unit)
    bool ringOn[3] = {false, true, false};                     // the yaw ring only, unless the full gizmo
};

// The two axes spanning plane handle kPlane + n: (axes[(n + 2) % 3], axes[(n + 1) % 3]), in the
// order that makes (a, axes[n], b) right-handed (planeTransform keeps its winding).
void planeAxes(int n, int& a, int& b);
// The model matrix for plane handle kPlane + n drawn with cubeMesh: a thin square between its
// two axes, kPlaneNear..kPlaneFar of `h.length` out along each.
glm::mat4 planeTransform(const Handles& h, int n);

// The handle under a ray (rayDir need not be unit), or kNone. Move/Scale pick the enabled axes:
// the ray passes within `radius` (world units, e.g. 0.08 * length) of the segment
// origin..origin + axis * length. Rotate picks the enabled rings: the ray hits a ring's plane
// (through the origin, normal its axis) within `radius` of the circle of radius `length`. Overlaps: the hit nearest along the ray wins.
// Move also picks a plane handle when both its axes are enabled: the ray crosses the square
// (a little slack round it).
int pick(const Handles& h, const glm::vec3& rayOrigin, const glm::vec3& rayDir, float radius);

// The parameter t (world units when `axis` is unit) along the line origin + t * axis of its
// closest point to the ray. Drag delta = axisParam(now) - axisParam(at grab). nullopt when the
// ray is (nearly) parallel to the axis: keep the last value.
std::optional<float> axisParam(const glm::vec3& origin, const glm::vec3& axis, const glm::vec3& rayOrigin,
                               const glm::vec3& rayDir);

// Where the ray meets the plane through `origin` with normal `normal`; nullopt when it is (nearly)
// parallel or the plane is behind. Drag delta = planeHit(now) - planeHit(at grab), already in the plane.
std::optional<glm::vec3> planeHit(const glm::vec3& origin, const glm::vec3& normal, const glm::vec3& rayOrigin,
                                  const glm::vec3& rayDir);

// The angle (radians, -pi..pi) around `axis` (unit) at `origin` where the ray hits the plane
// through `origin` normal to it, measured the right-handed way about the axis (counter-clockwise
// seen from its tip), so a drag that adds the swept angle turns a glm::rotate about the axis the
// same way. nullopt when the ray is parallel to the plane or the hit is behind.
std::optional<float> ringAngleAbout(const glm::vec3& origin, const glm::vec3& axis, const glm::vec3& rayOrigin,
                                    const glm::vec3& rayDir);

// The angle atan2(z, x) (radians, -pi..pi) around `origin` where the ray hits the plane
// y = origin.y. nullopt when the ray is parallel to the plane or the hit is behind it.
// Note: atan2(z, x) grows from +X towards +Z, which is a clockwise turn seen from above (+Y).
std::optional<float> ringAngle(const glm::vec3& origin, const glm::vec3& rayOrigin, const glm::vec3& rayDir);

} // namespace gizmo3d

} // namespace dangine
