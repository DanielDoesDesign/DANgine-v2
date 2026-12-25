#pragma once
// View-frustum culling: a camera's view volume as six world-space planes, a box test against it,
// and the bounds of a mesh to test. Pure maths (unit tested), matching the renderer's projection
// for the same camera and aspect (perspective or orthographic).
#include <dangine/camera.h>
#include <dangine/collision.h>
#include <dangine/renderer.h>

#include <glm/geometric.hpp>

#include <cmath>
#include <limits>

namespace dangine {

// The view volume: a point p is inside a plane when dot(xyz, p) + w >= 0 (xyz is the unit normal,
// pointing in).
struct Frustum {
    glm::vec4 planes[6]; // near, far, left, right, bottom, top

    // False only when the box lies wholly outside one plane. Conservative: a box just outside a
    // corner of the volume may still pass, which costs a draw but never drops a visible one.
    bool intersects(const AABB& box) const {
        for (const glm::vec4& p : planes) {
            const glm::vec3 far(p.x >= 0.0f ? box.max.x : box.min.x, p.y >= 0.0f ? box.max.y : box.min.y,
                                p.z >= 0.0f ? box.max.z : box.min.z); // the corner furthest along the normal
            if (glm::dot(glm::vec3(p), far) + p.w < 0.0f) return false;
        }
        return true;
    }
};

// The frustum `camera` sees at `aspect` (width / height of the viewport it is drawn into).
inline Frustum cameraFrustum(const Camera& camera, float aspect) {
    const glm::vec3 eye = camera.position, f = camera.forward(), r = camera.right(), u = camera.up();
    const auto plane = [](glm::vec3 n, glm::vec3 at) {
        n = glm::normalize(n);
        return glm::vec4(n, -glm::dot(n, at));
    };
    Frustum fr{};
    fr.planes[0] = plane(f, eye + f * camera.nearPlane);
    fr.planes[1] = plane(-f, eye + f * camera.farPlane);
    if (camera.ortho) {
        const float h = camera.orthoHeight * 0.5f, w = h * aspect;
        fr.planes[2] = plane(r, eye - r * w);
        fr.planes[3] = plane(-r, eye + r * w);
        fr.planes[4] = plane(u, eye - u * h);
        fr.planes[5] = plane(-u, eye + u * h);
    } else {
        const float ty = std::tan(camera.fovY * 0.5f), tx = ty * aspect;
        fr.planes[2] = plane(f * tx + r, eye);
        fr.planes[3] = plane(f * tx - r, eye);
        fr.planes[4] = plane(f * ty + u, eye);
        fr.planes[5] = plane(f * ty - u, eye);
    }
    return fr;
}

// The box around a mesh's vertices (in the mesh's own space; world space for level meshes drawn
// with an identity model matrix). An empty mesh gives an inverted box that no frustum intersects.
inline AABB meshBounds(const MeshData& mesh) {
    constexpr float big = std::numeric_limits<float>::max(); // not infinity: 0 * inf in the plane test is NaN
    AABB b{glm::vec3(big), glm::vec3(-big)};
    for (const Vertex& v : mesh.vertices) b.min = glm::min(b.min, v.position), b.max = glm::max(b.max, v.position);
    return b;
}

} // namespace dangine
