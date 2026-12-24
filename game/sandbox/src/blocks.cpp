#include "blocks.h"

#include <nlohmann/json.hpp>

#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cmath>

using nlohmann::json;
using namespace dangine;

namespace {

constexpr int kBlocksTag = 1; // CollisionWorld tag of every block collider
constexpr const char* kBlockoutTexture = "assets/textures/blockout.png";
// Ramp collider stair rise: well under the controller's step height, and small enough that
// walking up reads as a slope rather than a staircase.
constexpr float kRampStepRise = 0.05f;

struct Block {
    bool ramp = false;
    glm::vec3 pos{0.0f}, size{1.0f};
    float yawDeg = 0.0f;
    std::string tex;

    // Local corner (x in [-w/2, w/2], y in [0, h], z in [-d/2, d/2]) to world space.
    glm::vec3 world(const glm::vec3& local) const {
        const glm::mat4 m = glm::rotate(glm::translate(glm::mat4(1.0f), pos), glm::radians(yawDeg), {0, 1, 0});
        return glm::vec3(m * glm::vec4(local, 1.0f));
    }
    // World AABB of the local box [lo, hi] after the yaw: exact at multiples of 90 degrees,
    // larger otherwise (the collision world only has axis-aligned boxes).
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
    out.tex = j.value("tex", std::string());
    return true;
} catch (const json::exception&) { // a value of the wrong type
    return false;
}

std::string texturePath(const GameContext& ctx, const Block& b) {
    const bool surface = b.tex == "wall" || b.tex == "floor" || b.tex == "ceiling";
    if (!surface) return b.tex.empty() ? kBlockoutTexture : b.tex;
    if (ctx.terrain || ctx.surfaces.walls.empty()) return kBlockoutTexture; // only grid levels have them
    const glm::ivec2 tile = gridTileAt(*ctx.map, b.pos);
    return b.tex == "wall" ? ctx.surfaces.wall(tile) : b.tex == "floor" ? ctx.surfaces.floor(tile) : ctx.surfaces.ceiling(tile);
}

// Appends a face, p0..p3 counter-clockwise seen from outside (a triangle repeats p0 as p3).
// UVs are world-space, one texture repeat per map tile like the grid walls and floors, so big
// blocks tile instead of stretching: tops use world x/z, other faces their own plane (a
// horizontal tangent and the in-plane up), with v counted down from the wall top as on walls.
// Lit per vertex like the grid (cells of about a metre when there are lights to show).
void addFace(const GameContext& ctx, MeshData& m, const std::array<glm::vec3, 4>& p) {
    const glm::vec3 n = glm::normalize(glm::cross(p[1] - p[0], p[2] - p[0]));
    const float tile = ctx.map->tileSize, top = ctx.map->wallHeight;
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
    if (!ctx.terrain) shade = n.y > 0.5f ? 0.75f : n.y < -0.5f ? 0.55f : std::abs(n.x) > std::abs(n.z) ? 1.0f : 0.82f;
    const auto cells = [&](const glm::vec3& a, const glm::vec3& b) {
        return ctx.lighting.lights.empty() ? 1 : std::max(1, static_cast<int>(std::ceil(glm::length(b - a))));
    };
    const int na = std::max(cells(p[0], p[1]), cells(p[3], p[2])), nb = std::max(cells(p[0], p[3]), cells(p[1], p[2]));
    const auto base = static_cast<std::uint32_t>(m.vertices.size());
    for (int j = 0; j <= nb; ++j) {
        for (int i = 0; i <= na; ++i) {
            const float a = static_cast<float>(i) / na, b = static_cast<float>(j) / nb;
            const glm::vec3 q = glm::mix(glm::mix(p[0], p[1], a), glm::mix(p[3], p[2], a), b);
            const glm::vec3 light = sampleGridLight(*ctx.map, ctx.lighting, q, n) * shade;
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

void addBlockMesh(const GameContext& ctx, MeshData& m, const Block& b) {
    // Corner i: bit 0 = +x, bit 1 = top, bit 2 = +z (local).
    std::array<glm::vec3, 8> c;
    for (int i = 0; i < 8; ++i) {
        c[i] = b.world({(i & 1 ? 0.5f : -0.5f) * b.size.x, (i & 2) ? b.size.y : 0.0f, (i & 4 ? 0.5f : -0.5f) * b.size.z});
    }
    const auto face = [&](int i0, int i1, int i2, int i3) { addFace(ctx, m, {c[i0], c[i1], c[i2], c[i3]}); };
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

// The controller has no slopes, only boxes and a step-up (PlayerMoveSettings::stepHeight), so a
// ramp collides as a staircase of thin boxes under its slope: each step is kRampStepRise high
// and its front edge sits where the slope is half a rise above the step top, so the feet stay
// within half a rise of the drawn surface. Every step reaches the back, which makes the ramp
// solid from behind and from the sides.
void addBlockColliders(CollisionWorld& world, const Block& b) {
    const glm::vec3 half(b.size.x * 0.5f, 0.0f, b.size.z * 0.5f);
    if (!b.ramp) {
        world.addBox(b.bounds({-half.x, 0.0f, -half.z}, {half.x, b.size.y, half.z}), kBlocksTag);
        return;
    }
    const int steps = std::max(1, static_cast<int>(std::ceil(b.size.y / kRampStepRise)));
    for (int i = 1; i <= steps; ++i) {
        const float front = half.z - b.size.z * (static_cast<float>(i) - 0.5f) / static_cast<float>(steps);
        const float height = b.size.y * static_cast<float>(i) / static_cast<float>(steps);
        world.addBox(b.bounds({-half.x, 0.0f, -half.z}, {half.x, height, front}), kBlocksTag);
    }
}

} // namespace

void rebuildBlocks(GameContext& ctx, const json& blocks) {
    Renderer& r = *ctx.renderer;
    auto& statics = ctx.view.statics;
    for (const LevelView::Static& s : statics) {
        if (!s.block) continue;
        r.destroyMesh(s.mesh);
        if (s.edges) r.destroyMesh(s.edges);
    }
    statics.erase(std::remove_if(statics.begin(), statics.end(), [](const LevelView::Static& s) { return s.block; }),
                  statics.end());
    ctx.collision->removeBoxes(kBlocksTag);
    if (!blocks.is_array()) return;

    // One mesh per block, so the editor can tint one (ctx.highlightBlock / selectedBlock); blockouts are few.
    int index = -1;
    for (const json& j : blocks) {
        ++index;
        Block b;
        if (!parseBlock(j, b)) {
            log::warn("sandbox: block {}: needs \"shape\" box|ramp, \"pos\" [x,y,z] and a positive \"size\" [w,h,d]", j.dump());
            continue;
        }
        MeshData mesh;
        addBlockMesh(ctx, mesh, b);
        addBlockColliders(*ctx.collision, b);
        statics.push_back({r.createMesh(mesh), ctx.assets.texture(r, texturePath(ctx, b)), true, index, r.createMesh(featureEdges(mesh))});
    }
}
