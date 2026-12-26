#include <dangine/scene_level.h>

#include <dangine/collision.h>

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <format>
#include <limits>

namespace dangine {

namespace {

bool hasTriangles(const GltfNode& n) {
    return std::any_of(n.parts.begin(), n.parts.end(), [](const GltfPart& p) { return p.mesh.indices.size() >= 3; });
}

bool flag(const nlohmann::json& extras, const char* key) {
    if (!extras.is_object() || !extras.contains(key)) return false;
    const nlohmann::json& v = extras[key];
    if (v.is_boolean()) return v.get<bool>();
    if (v.is_number()) return v.get<double>() != 0.0;
    return !v.is_null();
}

// The area node a node lies under (itself included), -1 if none.
int areaNodeOf(const GltfModel& m, int node) {
    for (int n = node, guard = 0; n >= 0 && guard < 1024; n = m.nodes[static_cast<std::size_t>(n)].parent, ++guard) {
        if (m.nodes[static_cast<std::size_t>(n)].extras.contains("dg_area")) return n;
    }
    return -1;
}

void grow(AreaBounds& b, bool& any, const GltfNode& n) {
    for (const GltfPart& p : n.parts) {
        for (const Vertex& v : p.mesh.vertices) {
            if (!any) b.min = b.max = v.position, any = true;
            b.min = glm::min(b.min, v.position);
            b.max = glm::max(b.max, v.position);
        }
    }
}

// The distinct corners of a planar convex mesh, in order around their centre.
std::vector<glm::vec3> outline(const GltfNode& n) {
    std::vector<glm::vec3> pts;
    for (const GltfPart& p : n.parts) {
        for (const Vertex& v : p.mesh.vertices) {
            const bool dup = std::any_of(pts.begin(), pts.end(), [&](const glm::vec3& q) { return glm::dot(q - v.position, q - v.position) < 1e-8f; });
            if (!dup) pts.push_back(v.position);
        }
    }
    if (pts.size() < 3) return pts;
    glm::vec3 centre(0.0f);
    for (const glm::vec3& p : pts) centre += p;
    centre /= static_cast<float>(pts.size());
    glm::vec3 normal(0.0f); // Newell-style: the largest cross product about the centre
    for (std::size_t i = 0; i < pts.size(); ++i) {
        for (std::size_t j = i + 1; j < pts.size(); ++j) {
            const glm::vec3 c = glm::cross(pts[i] - centre, pts[j] - centre);
            if (glm::dot(c, c) > glm::dot(normal, normal)) normal = c;
        }
    }
    if (glm::dot(normal, normal) < 1e-12f) return pts;
    normal = glm::normalize(normal);
    const glm::vec3 u = glm::normalize(pts[0] - centre), w = glm::cross(normal, u);
    std::sort(pts.begin(), pts.end(), [&](const glm::vec3& a, const glm::vec3& b) {
        return std::atan2(glm::dot(a - centre, w), glm::dot(a - centre, u)) < std::atan2(glm::dot(b - centre, w), glm::dot(b - centre, u));
    });
    return pts;
}

} // namespace

int SceneLayout::find(const std::string& id) const {
    for (std::size_t i = 0; i < areas.size(); ++i) {
        if (areas[i].id == id) return static_cast<int>(i);
    }
    return -1;
}

SceneLayout readSceneLayout(const GltfModel& m) {
    SceneLayout out;
    std::vector<int> areaOfNode(m.nodes.size(), -1); // area index per area node
    for (std::size_t i = 0; i < m.nodes.size(); ++i) {
        const nlohmann::json& x = m.nodes[i].extras;
        if (!x.contains("dg_area")) continue;
        SceneArea a;
        a.id = x["dg_area"].is_string() ? x["dg_area"].get<std::string>() : m.nodes[i].name;
        a.node = static_cast<int>(i);
        a.extras = x;
        if (out.find(a.id) >= 0) {
            out.warnings.push_back(std::format("area '{}' appears twice; the second is left out", a.id));
            continue;
        }
        areaOfNode[i] = static_cast<int>(out.areas.size());
        out.areas.push_back(std::move(a));
    }
    std::vector<std::vector<int>> drawn(out.areas.size()); // drawn nodes that collide (no dg_nocollide)
    for (std::size_t i = 0; i < m.nodes.size(); ++i) {
        const GltfNode& n = m.nodes[i];
        if (!hasTriangles(n)) continue;
        const int an = areaNodeOf(m, static_cast<int>(i));
        const int area = an >= 0 ? areaOfNode[static_cast<std::size_t>(an)] : -1;
        if (n.extras.contains("dg_portal")) {
            const nlohmann::json& pj = n.extras["dg_portal"];
            ScenePortal p;
            p.node = static_cast<int>(i);
            if (pj.is_array() && pj.size() == 2 && pj[0].is_string() && pj[1].is_string()) {
                p.areas[0] = out.find(pj[0].get<std::string>());
                p.areas[1] = out.find(pj[1].get<std::string>());
            }
            if (p.areas[0] < 0 || p.areas[1] < 0 || p.areas[0] == p.areas[1]) {
                out.warnings.push_back(std::format("portal '{}' does not join two known areas; left out", n.name));
                continue;
            }
            p.polygon = outline(n);
            out.portals.push_back(std::move(p));
            continue;
        }
        if (area < 0) {
            out.warnings.push_back(std::format("mesh '{}' is in no area; left out", n.name));
            continue;
        }
        SceneArea& a = out.areas[static_cast<std::size_t>(area)];
        if (flag(n.extras, "dg_collision")) {
            a.collision.push_back(static_cast<int>(i));
            a.collisionMeshes = true;
        } else {
            a.render.push_back(static_cast<int>(i));
            if (!flag(n.extras, "dg_nocollide")) drawn[static_cast<std::size_t>(area)].push_back(static_cast<int>(i));
        }
    }
    for (std::size_t k = 0; k < out.areas.size(); ++k) {
        SceneArea& a = out.areas[k];
        if (!a.collisionMeshes) a.collision = drawn[k];
        bool any = false;
        for (int n : a.render) grow(a.bounds, any, m.nodes[static_cast<std::size_t>(n)]);
        for (int n : a.collision) grow(a.bounds, any, m.nodes[static_cast<std::size_t>(n)]);
    }
    return out;
}

std::size_t addSceneCollision(CollisionWorld& world, const GltfModel& m, const SceneLayout& layout, int tag) {
    std::size_t total = 0;
    std::vector<glm::vec3> corners;
    for (std::size_t k = 0; k < layout.areas.size(); ++k) {
        corners.clear();
        for (int n : layout.areas[k].collision) {
            for (const GltfPart& p : m.nodes[static_cast<std::size_t>(n)].parts) {
                for (const std::uint32_t i : p.mesh.indices) corners.push_back(p.mesh.vertices[i].position);
            }
        }
        corners.resize(corners.size() / 3 * 3);
        if (corners.empty()) continue;
        world.addTriangleMesh(corners, static_cast<int>(k), tag);
        total += corners.size() / 3;
    }
    return total;
}

AreaGraph sceneAreaGraph(const SceneLayout& layout) {
    AreaGraph g;
    for (std::size_t k = 0; k < layout.areas.size(); ++k) {
        Area a;
        a.id = static_cast<int>(k);
        a.bounds = layout.areas[k].bounds;
        g.areas.push_back(std::move(a));
    }
    for (const ScenePortal& sp : layout.portals) {
        AreaPortal p;
        p.areas[0] = sp.areas[0];
        p.areas[1] = sp.areas[1];
        p.polygon = sp.polygon;
        const int id = static_cast<int>(g.portals.size());
        g.areas[static_cast<std::size_t>(p.areas[0])].portals.push_back(id);
        g.areas[static_cast<std::size_t>(p.areas[1])].portals.push_back(id);
        g.portals.push_back(std::move(p));
    }
    return g;
}

int sceneAreaAt(const CollisionWorld& world, const AreaGraph& graph, const glm::vec3& position) {
    const glm::vec3 down(0.0f, -1.0f, 0.0f);
    glm::vec3 from = position + glm::vec3(0.0f, 0.5f, 0.0f);
    for (int tries = 0; tries < 4; ++tries) {
        RayHit hit;
        if (!world.raycast(from, down, 64.0f, hit)) break;
        if (hit.area >= 0 && hit.area < static_cast<int>(graph.areas.size())) {
            // Over the area's top (a camera flying above the cave sees its floor's front faces): not in it.
            if (position.y > graph.areas[static_cast<std::size_t>(hit.area)].bounds.max.y + 0.01f) break;
            return hit.area;
        }
        from = hit.point + down * 0.01f; // a solid of no area (a block, a prop): look past it
    }
    int best = -1;
    float bestVolume = std::numeric_limits<float>::max();
    for (const Area& a : graph.areas) {
        const AreaBounds& b = a.bounds;
        if (position.x < b.min.x || position.x > b.max.x || position.y < b.min.y - 0.01f || position.y > b.max.y ||
            position.z < b.min.z || position.z > b.max.z)
            continue;
        const glm::vec3 size = b.max - b.min;
        if (const float v = size.x * size.y * size.z; v < bestVolume) bestVolume = v, best = a.id;
    }
    return best;
}

} // namespace dangine
