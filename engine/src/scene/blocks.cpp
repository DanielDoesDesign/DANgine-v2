#include <dangine/blocks.h>
#include <dangine/frustum.h>
#include <dangine/log.h>
#include <dangine/mesh_edges.h>

#include <nlohmann/json.hpp>

#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace dangine {

using nlohmann::json;

namespace {

constexpr int kBlocksTag = 1; // CollisionWorld tag of every block collider
constexpr const char* kBlockoutTexture = "assets/textures/blockout.png";

struct Block {
    bool ramp = false;
    glm::vec3 pos{0.0f}, size{1.0f};
    float yawDeg = 0.0f, pitchDeg = 0.0f, rollDeg = 0.0f; // yaw, then tilt about local x, then local z
    std::string tex;

    // Local corner (x in [-w/2, w/2], y in [0, h], z in [-d/2, d/2]) to world space.
    glm::vec3 world(const glm::vec3& local) const {
        glm::mat4 m = glm::rotate(glm::translate(glm::mat4(1.0f), pos), glm::radians(yawDeg), {0, 1, 0});
        if (pitchDeg != 0.0f) m = glm::rotate(m, glm::radians(pitchDeg), {1, 0, 0});
        if (rollDeg != 0.0f) m = glm::rotate(m, glm::radians(rollDeg), {0, 0, 1});
        return glm::vec3(m * glm::vec4(local, 1.0f));
    }
    // World AABB of the local box [lo, hi] after the yaw (exact at multiples of 90 degrees).
    AABB bounds(const glm::vec3& lo, const glm::vec3& hi) const {
        AABB b{glm::vec3(1e30f), glm::vec3(-1e30f)};
        for (int i = 0; i < 8; ++i) {
            const glm::vec3 p = world({(i & 1) ? hi.x : lo.x, (i & 2) ? hi.y : lo.y, (i & 4) ? hi.z : lo.z});
            b.min = glm::min(b.min, p);
            b.max = glm::max(b.max, p);
        }
        return b;
    }
};

bool parseBlock(const json& j, Block& out) try {
    const json pos = j.value("pos", json()), size = j.value("size", json());
    if (!pos.is_array() || pos.size() != 3 || !size.is_array() || size.size() != 3) return false;
    out.pos = {pos[0].get<float>(), pos[1].get<float>(), pos[2].get<float>()};
    out.size = {size[0].get<float>(), size[1].get<float>(), size[2].get<float>()};
    if (out.size.x <= 0.0f || out.size.y <= 0.0f || out.size.z <= 0.0f) return false;
    const std::string shape = j.value("shape", std::string("box"));
    if (shape != "box" && shape != "ramp") return false;
    out.ramp = shape == "ramp";
    out.yawDeg = j.value("yaw", 0.0f);
    out.pitchDeg = j.value("pitch", 0.0f);
    out.rollDeg = j.value("roll", 0.0f);
    out.tex = j.value("tex", std::string());
    return true;
} catch (const json::exception&) { // a value of the wrong type
    return false;
}

std::string texturePath(const Scene& scene, const Block& b) {
    const bool surface = b.tex == "wall" || b.tex == "floor" || b.tex == "ceiling";
    if (!surface) return b.tex.empty() ? kBlockoutTexture : b.tex;
    if (scene.world.terrain || scene.world.surfaces.walls.empty()) return kBlockoutTexture; // only grid levels have them
    const glm::ivec2 tile = gridTileAt(scene.world.map, b.pos);
    return b.tex == "wall" ? scene.world.surfaces.wall(tile) : b.tex == "floor" ? scene.world.surfaces.floor(tile) : scene.world.surfaces.ceiling(tile);
}

// Appends a face, p0..p3 counter-clockwise seen from outside (a triangle repeats p0 as p3).
// UVs are world-space, one texture repeat per map tile like the grid walls and floors, so big
// blocks tile instead of stretching: tops use world x/z, other faces their own plane (a
// horizontal tangent and the in-plane up), with v counted down from the wall top as on walls.
// Lit per vertex like the grid (cells of about a metre when there are lights to show).
void addFace(const Scene& scene, MeshData& m, const std::array<glm::vec3, 4>& p) {
    const glm::vec3 n = glm::normalize(glm::cross(p[1] - p[0], p[2] - p[0]));
    const float tile = scene.world.map.tileSize, top = scene.world.map.wallHeight;
    glm::vec3 t(1, 0, 0), up(0, 0, 1);
    if (std::abs(n.y) < 0.99f) {
        t = glm::normalize(glm::vec3(-n.z, 0.0f, n.x));
        up = glm::cross(t, n);
    }
    const auto uv = [&](const glm::vec3& q) {
        return std::abs(n.y) < 0.99f ? glm::vec2(glm::dot(q, t), top - glm::dot(q, up)) / tile : glm::vec2(q.x, q.z) / tile;
    };
    // Grid-style fake directional shading indoors; outdoors the sun does it.
    float shade = 1.0f;
    if (!scene.world.terrain) shade = n.y > 0.5f ? 0.75f : n.y < -0.5f ? 0.55f : std::abs(n.x) > std::abs(n.z) ? 1.0f : 0.82f;
    const auto cells = [&](const glm::vec3& a, const glm::vec3& b) {
        return scene.world.lighting.lights.empty() ? 1 : std::max(1, static_cast<int>(std::ceil(glm::length(b - a))));
    };
    const int na = std::max(cells(p[0], p[1]), cells(p[3], p[2])), nb = std::max(cells(p[0], p[3]), cells(p[1], p[2]));
    const auto base = static_cast<std::uint32_t>(m.vertices.size());
    for (int j = 0; j <= nb; ++j) {
        for (int i = 0; i <= na; ++i) {
            const float a = static_cast<float>(i) / na, b = static_cast<float>(j) / nb;
            const glm::vec3 q = glm::mix(glm::mix(p[0], p[1], a), glm::mix(p[3], p[2], a), b);
            const glm::vec3 light = sampleGridLight(scene.world.map, scene.world.lighting, q, n) * shade;
            m.vertices.push_back(Vertex{q, n, uv(q), glm::vec4(light, 1.0f)});
        }
    }
    const auto at = [&](int i, int j) { return base + static_cast<std::uint32_t>(j * (na + 1) + i); };
    for (int j = 0; j < nb; ++j) {
        for (int i = 0; i < na; ++i) {
            for (std::uint32_t v : {at(i, j), at(i + 1, j), at(i + 1, j + 1), at(i, j), at(i + 1, j + 1), at(i, j + 1)}) {
                m.indices.push_back(v);
            }
        }
    }
}

void addBlockMesh(const Scene& scene, MeshData& m, const Block& b) {
    // Corner i: bit 0 = +x, bit 1 = top, bit 2 = +z (local).
    std::array<glm::vec3, 8> c;
    for (int i = 0; i < 8; ++i) {
        c[i] = b.world({(i & 1 ? 0.5f : -0.5f) * b.size.x, (i & 2) ? b.size.y : 0.0f, (i & 4 ? 0.5f : -0.5f) * b.size.z});
    }
    const auto face = [&](int i0, int i1, int i2, int i3) { addFace(scene, m, {c[i0], c[i1], c[i2], c[i3]}); };
    face(0, 1, 5, 4); // bottom
    face(1, 0, 2, 3); // -z: the box side, the ramp's high back
    if (b.ramp) {
        face(2, 4, 5, 3); // slope, from the high back edge down to the low front edge
        face(5, 1, 3, 5); // +x triangle
        face(4, 2, 0, 4); // -x triangle
    } else {
        face(2, 6, 7, 3); // top
        face(4, 5, 7, 6); // +z
        face(5, 1, 3, 7); // +x
        face(0, 4, 6, 2); // -x
    }
}

// The block's eight (box) or six (ramp) corners, exactly as addBlockMesh draws them.
std::vector<glm::vec3> blockCorners(const Block& b) {
    std::vector<glm::vec3> c;
    for (int i = 0; i < 8; ++i) {
        const bool top = (i & 2) != 0, back = (i & 4) == 0; // the ramp's top is only its -z (back) edge
        if (b.ramp && top && !back) continue;
        c.push_back(b.world({(i & 1 ? 0.5f : -0.5f) * b.size.x, top ? b.size.y : 0.0f, (i & 4 ? 0.5f : -0.5f) * b.size.z}));
    }
    return c;
}

// A box turned by a multiple of 90 degrees is an AABB; anything else (turned boxes, ramps) is a
// brush matching its mesh.
bool axisAligned(const Block& b) {
    const float quarter = b.yawDeg / 90.0f;
    return !b.ramp && std::abs(quarter - std::round(quarter)) < 1e-4f && b.pitchDeg == 0.0f && b.rollDeg == 0.0f;
}

void addBlockColliders(CollisionWorld& world, const Block& b) {
    if (axisAligned(b)) {
        world.addBox(b.bounds({-b.size.x * 0.5f, 0.0f, -b.size.z * 0.5f}, {b.size.x * 0.5f, b.size.y, b.size.z * 0.5f}), kBlocksTag);
    } else {
        world.addBrush(brushFromPoints(blockCorners(b)), kBlocksTag);
    }
}

} // namespace

void rebuildBlocks(Scene& scene, const json& blocks) {
    Renderer& r = *scene.renderer;
    auto& statics = scene.world.view.statics;
    for (const LevelView::Static& s : statics) {
        if (!s.block) continue;
        r.destroyMesh(s.mesh);
        if (s.edges) r.destroyMesh(s.edges);
    }
    statics.erase(std::remove_if(statics.begin(), statics.end(), [](const LevelView::Static& s) { return s.block; }),
                  statics.end());
    scene.world.collision.removeTagged(kBlocksTag);
    if (!blocks.is_array()) return;

    // One mesh per block, so the editor can tint one (scene.highlightBlock / selectedBlock); blockouts are few.
    int index = -1;
    for (const json& j : blocks) {
        ++index;
        Block b;
        if (!parseBlock(j, b)) {
            log::warn("block {}: needs \"shape\" box|ramp, \"pos\" [x,y,z] and a positive \"size\" [w,h,d]", j.dump());
            continue;
        }
        MeshData mesh;
        addBlockMesh(scene, mesh, b);
        addBlockColliders(scene.world.collision, b);
        statics.push_back({r.createMesh(mesh), scene.assets.texture(r, texturePath(scene, b)), true, index, r.createMesh(featureEdges(mesh))});
        statics.back().bounds = meshBounds(mesh);
    }
}

int raycastBlocks(const json& blocks, const glm::vec3& origin, const glm::vec3& dir, float maxDist, RayHit& hit) {
    if (!blocks.is_array()) return -1;
    CollisionWorld world(static_cast<std::uint32_t>(blocks.size()) * 8 + 8); // blockouts are few
    std::vector<std::pair<ColliderId, int>> firstIds; // each block's first collider, in order
    int index = -1;
    for (const json& j : blocks) {
        ++index;
        Block b;
        if (!parseBlock(j, b)) continue;
        firstIds.emplace_back(world.nextId(), index);
        addBlockColliders(world, b);
    }
    if (!world.raycast(origin, dir, maxDist, hit)) return -1;
    int best = -1;
    for (const auto& [first, i] : firstIds) {
        if (hit.collider >= first) best = i;
    }
    return best;
}

} // namespace dangine
