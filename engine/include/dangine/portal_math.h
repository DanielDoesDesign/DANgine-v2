#pragma once
// Linked-portal maths (pure functions, unit tested): the oblique near plane that clips what lies
// between the camera and a portal, the transform from one world to another through a portal,
// the screen rectangle a portal covers and the crossing test.
//
// Portal frames: a portal's frame is a world transform whose local +Z is the portal's front
// normal (the side you walk in from), so you go through it travelling along local -Z, the way
// a camera with the frame's yaw looks (yaw 0 looks down -Z, see Camera). Portal polygons are
// convex and wound counter-clockwise seen from the front.
#include <glm/glm.hpp>

#include <span>

namespace dangine {

// Lengyel's oblique near plane: replaces proj's near plane with `clipPlaneView` (a view-space
// plane a*x + b*y + c*z + d = 0, the kept side positive; the camera must be on the negative side)
// and tilts the far plane to keep the frustum tight. zeroToOne picks the clip depth convention:
// 0..1 (the engine's, see cameraProjection) or GL's default -1..1.
glm::mat4 obliqueProjection(const glm::mat4& proj, const glm::vec4& clipPlaneView, bool zeroToOne = true);

// A world-space plane (through `point`, kept side along `normal`) as a view-space plane for obliqueProjection.
glm::vec4 viewSpacePlane(const glm::mat4& view, const glm::vec3& point, const glm::vec3& normal);

// A portal frame from a position and a yaw (radians, + turns left; yaw 0's front faces +Z).
glm::mat4 portalFrame(const glm::vec3& position, float yaw);

// World A to world B through a portal: what is just behind `src` (gone through it) comes out just
// in front of `dst`, turned 180 degrees so you face out of it. Through and back is
// portalTransform(dst, src), the inverse.
glm::mat4 portalTransform(const glm::mat4& srcFrame, const glm::mat4& dstFrame);

// Applying a portal transform. The view matrix is the one to draw the far side with.
glm::mat4 portalView(const glm::mat4& portal, const glm::mat4& view);
glm::vec3 portalPoint(const glm::mat4& portal, const glm::vec3& p);
glm::vec3 portalVector(const glm::mat4& portal, const glm::vec3& v); // velocities, directions
float portalYaw(const glm::mat4& portal, float yaw);                  // Camera yaw, wrapped to -pi..pi

// A screen rectangle in NDC (-1..1 both axes, +Y up).
struct PortalRect {
    glm::vec2 min{0.0f}, max{0.0f};
    bool empty = true;
};

// The NDC rectangle a convex polygon covers, clipped against the camera plane (so a polygon the
// camera stands in still covers the right part of the screen) and to the screen. Empty if it is
// wholly behind the camera or off screen.
PortalRect portalScreenRect(std::span<const glm::vec3> polygon, const glm::mat4& viewProj);

// Did a point moving from prevPos to newPos pass through the polygon from its front to its back?
bool crossedPortal(const glm::vec3& prevPos, const glm::vec3& newPos, std::span<const glm::vec3> polygon);

} // namespace dangine
