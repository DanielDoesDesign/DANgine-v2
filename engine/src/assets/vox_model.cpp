// MagicaVoxel .vox to a model (model.h): chunks MAIN > SIZE, XYZI, RGBA (others skipped), the first
// model only. Greedy meshing per face direction: in each slice, the faces open to air form a mask
// of colours, and runs of one colour merge into rectangles.
#include <dangine/model.h>

#include "render/render_util.h"

#include <array>
#include <cstdint>
#include <cstring>

namespace dangine {

namespace {
std::uint32_t u32(std::string_view b, std::size_t at) {
    std::uint32_t v = 0;
    std::memcpy(&v, b.data() + at, 4); // little-endian, as the file and the target
    return v;
}

struct Grid {
    int sx = 0, sy = 0, sz = 0; // vox axes: x right, y back, z up
    std::vector<std::uint8_t> cell; // palette index, 0 empty
    std::uint8_t at(int x, int y, int z) const {
        if (x < 0 || y < 0 || z < 0 || x >= sx || y >= sy || z >= sz) return 0;
        return cell[(static_cast<std::size_t>(z) * sy + y) * sx + x];
    }
};
} // namespace

bool parseVoxModel(std::string_view b, ObjModel& out, std::string& error, float voxelSize) {
    out = {};
    if (b.size() < 20 || b.substr(0, 4) != "VOX ") return error = "not a .vox file", false;
    if (b.substr(8, 4) != "MAIN") return error = "no MAIN chunk", false;
    Grid g;
    bool haveSize = false, haveVoxels = false, havePalette = false;
    std::array<std::uint32_t, 256> palette{};
    std::size_t pos = 8 + 12 + u32(b, 12); // MAIN's children follow its (empty) content
    while (pos + 12 <= b.size()) {
        const std::string_view tag = b.substr(pos, 4);
        const std::uint32_t content = u32(b, pos + 4), children = u32(b, pos + 8);
        const std::size_t data = pos + 12;
        if (data + content > b.size()) return error = "truncated chunk", false;
        if (tag == "SIZE" && !haveSize) {
            g.sx = static_cast<int>(u32(b, data)), g.sy = static_cast<int>(u32(b, data + 4)), g.sz = static_cast<int>(u32(b, data + 8));
            if (g.sx <= 0 || g.sy <= 0 || g.sz <= 0 || g.sx > 256 || g.sy > 256 || g.sz > 256) return error = "bad SIZE", false;
            g.cell.assign(static_cast<std::size_t>(g.sx) * g.sy * g.sz, 0);
            haveSize = true;
        } else if (tag == "XYZI" && haveSize && !haveVoxels) {
            const std::uint32_t n = u32(b, data);
            if (4 + static_cast<std::size_t>(n) * 4 > content) return error = "bad XYZI", false;
            for (std::uint32_t i = 0; i < n; ++i) {
                const auto* v = reinterpret_cast<const std::uint8_t*>(b.data() + data + 4 + i * 4);
                if (v[0] < g.sx && v[1] < g.sy && v[2] < g.sz) g.cell[(static_cast<std::size_t>(v[2]) * g.sy + v[1]) * g.sx + v[0]] = v[3];
            }
            haveVoxels = true;
        } else if (tag == "RGBA" && content >= 1024) {
            for (int i = 0; i < 255; ++i) palette[static_cast<std::size_t>(i + 1)] = u32(b, data + static_cast<std::size_t>(i) * 4); // index i+1 is entry i
            havePalette = true;
        }
        pos = data + content + children; // chunks inside others (nTRN, ...) are skipped with them
    }
    if (!haveVoxels) return error = "no voxels", false;

    ModelPart part;
    MeshData& mesh = part.mesh;
    const glm::vec3 centre(g.sx * 0.5f, 0.0f, g.sy * 0.5f);
    // A vox point (x, y, z) in engine space: x, z up, -y back; centred, on the ground.
    const auto world = [&](float x, float y, float z) { return (glm::vec3(x, z, g.sy - y) - centre) * voxelSize; };
    const auto colour = [&](std::uint8_t i) {
        if (!havePalette) return glm::vec4(0.7f, 0.7f, 0.7f, 1.0f);
        const std::uint32_t c = palette[i];
        return glm::vec4(c & 0xFF, (c >> 8) & 0xFF, (c >> 16) & 0xFF, 255.0f) / 255.0f;
    };
    // The six directions, each a vox axis `d` and a side; `u`, `v` the other two axes.
    const int size[3] = {g.sx, g.sy, g.sz};
    std::vector<std::uint8_t> mask;
    for (int d = 0; d < 3; ++d) {
        const int u = (d + 1) % 3, v = (d + 2) % 3;
        mask.assign(static_cast<std::size_t>(size[u]) * size[v], 0);
        for (int side = 0; side < 2; ++side) {
            const int step = side == 0 ? -1 : 1;
            for (int slice = 0; slice < size[d]; ++slice) {
                int c[3];
                for (int j = 0; j < size[v]; ++j)
                    for (int i = 0; i < size[u]; ++i) {
                        c[d] = slice, c[u] = i, c[v] = j;
                        const std::uint8_t here = g.at(c[0], c[1], c[2]);
                        c[d] = slice + step;
                        mask[static_cast<std::size_t>(j) * size[u] + i] = here && !g.at(c[0], c[1], c[2]) ? here : 0;
                    }
                for (int j = 0; j < size[v]; ++j)
                    for (int i = 0; i < size[u];) {
                        const std::uint8_t m = mask[static_cast<std::size_t>(j) * size[u] + i];
                        if (!m) {
                            ++i;
                            continue;
                        }
                        int w = 1, h = 1;
                        while (i + w < size[u] && mask[static_cast<std::size_t>(j) * size[u] + i + w] == m) ++w;
                        for (bool grow = true; grow && j + h < size[v]; ++h) {
                            for (int k = 0; k < w; ++k)
                                if (mask[static_cast<std::size_t>(j + h) * size[u] + i + k] != m) {
                                    grow = false;
                                    break;
                                }
                            if (!grow) break;
                        }
                        for (int y = 0; y < h; ++y)
                            for (int x = 0; x < w; ++x) mask[static_cast<std::size_t>(j + y) * size[u] + i + x] = 0;
                        // The quad on the face plane: corners along u and v.
                        float p[4][3];
                        const float plane = static_cast<float>(slice + side);
                        const int corner[4][2] = {{0, 0}, {w, 0}, {w, h}, {0, h}};
                        for (int k = 0; k < 4; ++k) {
                            p[k][d] = plane, p[k][u] = static_cast<float>(i + corner[k][0]), p[k][v] = static_cast<float>(j + corner[k][1]);
                        }
                        glm::vec3 voxNormal(0.0f);
                        voxNormal[d] = static_cast<float>(step);
                        const glm::vec3 normal(voxNormal.x, voxNormal.z, -voxNormal.y);
                        const auto base = static_cast<std::uint32_t>(mesh.vertices.size());
                        for (int k = 0; k < 4; ++k)
                            mesh.vertices.push_back({.position = world(p[k][0], p[k][1], p[k][2]), .normal = normal, .uv = {0.0f, 0.0f}, .color = colour(m)});
                        // Counter-clockwise seen from outside: the winding follows the normal.
                        const glm::vec3 e1 = mesh.vertices[base + 1].position - mesh.vertices[base].position;
                        const glm::vec3 e2 = mesh.vertices[base + 2].position - mesh.vertices[base].position;
                        const bool ccw = glm::dot(glm::cross(e1, e2), normal) > 0.0f;
                        const std::uint32_t order[6] = {0, 1, 2, 0, 2, 3}, flipped[6] = {0, 2, 1, 0, 3, 2};
                        for (const std::uint32_t k : ccw ? order : flipped) mesh.indices.push_back(base + k);
                        i += w;
                    }
            }
        }
    }
    if (mesh.vertices.empty()) return error = "no visible voxels", false;
    out.boundsMin = glm::vec3(1e30f), out.boundsMax = glm::vec3(-1e30f);
    for (const Vertex& vx : mesh.vertices) out.boundsMin = glm::min(out.boundsMin, vx.position), out.boundsMax = glm::max(out.boundsMax, vx.position);
    out.objects.push_back({.name = "", .boundsMin = out.boundsMin, .boundsMax = out.boundsMax});
    out.parts.push_back(std::move(part));
    return true;
}

bool loadVoxModel(const std::string& relativePath, ObjModel& out, std::string& error, float voxelSize) {
    bool ok = false;
    const std::string bytes = readAssetFile(relativePath, &ok);
    if (!ok) return error = "cannot read " + relativePath, false;
    return parseVoxModel(bytes, out, error, voxelSize);
}

} // namespace dangine
