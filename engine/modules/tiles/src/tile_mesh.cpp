#include <dangine/tiles/tile_mesh.h>

#include <glm/geometric.hpp>
#include <glm/vec2.hpp>
#include <glm/vec4.hpp>

#include <algorithm>
#include <cmath>

namespace dangine::tiles {

TileMaterials identityMaterials(int columns, int rows, int cellPixels) {
    TileMaterials m;
    m.columns = columns;
    m.rows = rows;
    m.cellPixels = cellPixels;
    for (int i = 0; i < columns * rows; ++i) m.layers.push_back(i);
    return m;
}

namespace {

// Outward directions of the top's edges (corner i to i + 1): north, east, south, west.
constexpr glm::vec3 kEdgeOut[4] = {{0, 0, -1}, {1, 0, 0}, {0, 0, 1}, {-1, 0, 0}};

struct Builder {
    const TileLook& look;
    TileChunkMesh& out;

    glm::vec3 light(const glm::vec3& n) const {
        return look.lit ? glm::vec3(1.0f) : look.ambient + look.sunColor * std::max(0.0f, glm::dot(n, look.toSun));
    }

    // One collision triangle facing `outward`; degenerate ones are dropped.
    void solid(glm::vec3 a, glm::vec3 b, glm::vec3 c, const glm::vec3& outward) {
        const glm::vec3 n = glm::cross(b - a, c - a);
        if (glm::dot(n, n) < 1e-12f) return;
        if (glm::dot(n, outward) < 0.0f) std::swap(b, c);
        out.collision.insert(out.collision.end(), {a, b, c});
    }

    // One drawn triangle facing `outward` (its winding flipped if need be), into `mesh`, and into the
    // collision when `collide`. Degenerate triangles (a skirt's corner at the base) are dropped. True when added.
    bool tri(MeshData& mesh, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec2 ua, glm::vec2 ub, glm::vec2 uc,
             const glm::vec3& outward, const glm::vec3& colour, bool collide = true) {
        glm::vec3 n = glm::cross(b - a, c - a);
        const float len = glm::length(n);
        if (len < 1e-6f) return false;
        n /= len;
        if (glm::dot(n, outward) < 0.0f) std::swap(b, c), std::swap(ub, uc), n = -n;
        const glm::vec4 col(colour * light(n), 1.0f);
        const auto base = static_cast<std::uint32_t>(mesh.vertices.size());
        mesh.vertices.push_back({a, n, ua, col});
        mesh.vertices.push_back({b, n, ub, col});
        mesh.vertices.push_back({c, n, uc, col});
        mesh.indices.insert(mesh.indices.end(), {base, base + 1, base + 2});
        if (collide) out.collision.insert(out.collision.end(), {a, b, c});
        return true;
    }
};

} // namespace

TileChunkMesh buildTileChunk(const TileMap& map, const TileMaterials& materials, const TileLook& look, int cx, int cz) {
    TileChunkMesh out;
    out.textured.lit = out.coloured.lit = look.lit; // the renderer lights them
    Builder b{look, out};
    const int x0 = cx * kChunkTiles, z0 = cz * kChunkTiles;
    const int x1 = std::min(x0 + kChunkTiles, map.width), z1 = std::min(z0 + kChunkTiles, map.height);
    const float inset = 0.5f / static_cast<float>(std::max(materials.cellPixels, 1));
    const glm::vec3 white(1.0f);

    for (int z = z0; z < z1; ++z) {
        for (int x = x0; x < x1; ++x) {
            const Tile& t = map.at(x, z);
            const int layer = materials.layerOf(t.material);
            const bool textured = layer > 0;
            MeshData& mesh = textured ? out.textured : out.coloured;
            glm::vec3 colour = white;
            if (!textured) {
                colour = glm::vec3(t.color[0], t.color[1], t.color[2]) / 255.0f;
                if (t.color[0] == 0 && t.color[1] == 0 && t.color[2] == 0) colour = {0.3f, 0.8f, 0.3f}; // unset: green
            }
            // A UV in [0, 1]^2 on the tile, placed in the material's atlas cell.
            const glm::vec2 cell(static_cast<float>(layer % std::max(materials.columns, 1)), static_cast<float>(layer / std::max(materials.columns, 1)));
            const glm::vec2 grid(static_cast<float>(std::max(materials.columns, 1)), static_cast<float>(std::max(materials.rows, 1)));
            const auto uv = [&](glm::vec2 local) {
                if (!textured) return local;
                return (cell + glm::vec2(inset) + local * (1.0f - 2.0f * inset)) / grid;
            };

            // Top: the fan around the centre. A flat top collides as two triangles (the same plane).
            const std::array<glm::vec3, 4> c = tileTopCorners(map, x, z);
            const glm::vec3 m = tileTopCentre(map, x, z);
            const bool flat = c[0].y == m.y && c[1].y == m.y && c[2].y == m.y && c[3].y == m.y;
            constexpr glm::vec2 cornerUv[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
            for (int i = 0; i < 4; ++i) {
                const int n = (i + 1) % 4;
                out.tops += b.tri(mesh, c[i], c[n], m, uv(cornerUv[i]), uv(cornerUv[n]), uv({0.5f, 0.5f}), {0, 1, 0}, colour, !flat);
            }
            if (flat) b.solid(c[0], c[1], c[2], {0, 1, 0}), b.solid(c[0], c[2], c[3], {0, 1, 0});
            // Skirts: a raised edge drops to the tile's base.
            const float base = t.level * kStepHeight;
            for (int i = 0; i < 4; ++i) {
                const int n = (i + 1) % 4;
                const glm::vec3 a = c[i], e = c[n];
                if (std::abs(a.y - base) < 1e-5f && std::abs(e.y - base) < 1e-5f) continue;
                const glm::vec3 ba(a.x, base, a.z), be(e.x, base, e.z);
                out.skirts += b.tri(mesh, a, ba, e, uv({0, 0}), uv({0, 1}), uv({1, 0}), kEdgeOut[i], colour);
                out.skirts += b.tri(mesh, e, ba, be, uv({1, 0}), uv({0, 1}), uv({1, 1}), kEdgeOut[i], colour);
            }
            // Walls down to each lower neighbour (outside the map: level 0), in 0.5 m quads.
            constexpr int dirs[4][2] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}};
            for (const auto& d : dirs) {
                const int nx = x + d[0], nz = z + d[1];
                const int below = map.contains(nx, nz) ? map.at(nx, nz).level : 0;
                if (t.level <= below) continue;
                // The face's two bottom corners, along the shared edge.
                const float fx = static_cast<float>(x), fz = static_cast<float>(z);
                glm::vec2 p0, p1;
                if (d[0] == 1) p0 = {fx + 1, fz}, p1 = {fx + 1, fz + 1};
                else if (d[1] == 1) p0 = {fx + 1, fz + 1}, p1 = {fx, fz + 1};
                else if (d[0] == -1) p0 = {fx, fz + 1}, p1 = {fx, fz};
                else p0 = {fx, fz}, p1 = {fx + 1, fz};
                const glm::vec3 outward(static_cast<float>(d[0]), 0.0f, static_cast<float>(d[1]));
                const int quads = t.level - below;
                for (int step = 0; step < quads; ++step) { // step 0: the top quad, the brightest
                    const float hi = (t.level - step) * kStepHeight, lo = hi - kStepHeight;
                    const glm::vec3 col = look.wallColor * std::clamp(1.0f - step * look.wallDarken, 0.0f, 1.0f);
                    const glm::vec3 b0(p0.x, lo, p0.y), b1(p1.x, lo, p1.y), t1(p1.x, hi, p1.y), t0(p0.x, hi, p0.y);
                    out.walls += b.tri(out.coloured, b0, b1, t1, {0, 1}, {1, 1}, {1, 0}, outward, col, false);
                    out.walls += b.tri(out.coloured, b0, t1, t0, {0, 1}, {1, 0}, {0, 0}, outward, col, false);
                }
                // It collides as one quad, its whole height.
                const float hi = t.level * kStepHeight, lo = below * kStepHeight;
                const glm::vec3 b0(p0.x, lo, p0.y), b1(p1.x, lo, p1.y), t1(p1.x, hi, p1.y), t0(p0.x, hi, p0.y);
                b.solid(b0, b1, t1, outward), b.solid(b0, t1, t0, outward);
            }
        }
    }
    return out;
}

} // namespace dangine::tiles
