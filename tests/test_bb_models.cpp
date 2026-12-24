// The Blockbench prop set (tools/blockbench/scripts/assets.js) promises one texel density:
// 16 texels per metre on every face, so no texture is stretched or squashed. Checked on the
// exported files: every triangle edge is as long in texels as in metres x 16.
#include <dangine/model.h>

#include <doctest/doctest.h>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace {

std::string slurp(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

// Width and height from a PNG's IHDR (big-endian, bytes 16..23).
bool pngSize(const std::filesystem::path& p, int& w, int& h) {
    const std::string b = slurp(p);
    if (b.size() < 24 || b.compare(1, 3, "PNG") != 0) return false;
    const auto be = [&](std::size_t o) {
        return (static_cast<unsigned char>(b[o]) << 24) | (static_cast<unsigned char>(b[o + 1]) << 16) |
               (static_cast<unsigned char>(b[o + 2]) << 8) | static_cast<unsigned char>(b[o + 3]);
    };
    w = static_cast<int>(be(16));
    h = static_cast<int>(be(20));
    return true;
}

} // namespace

TEST_CASE("blockbench props: 16 texels per metre on every face edge") {
    const std::filesystem::path dir = std::filesystem::path(DANGINE_SOURCE_DIR) / "game/sandbox/assets/models/bb";
    REQUIRE(std::filesystem::is_directory(dir));
    int models = 0;
    for (const auto& entry : std::filesystem::directory_iterator(dir)) {
        if (entry.path().extension() != ".obj") continue;
        const std::string name = entry.path().stem().string();
        CAPTURE(name);
        dangine::ObjModel m;
        std::string error;
        const std::filesystem::path mtl = entry.path().parent_path() / (name + ".mtl");
        REQUIRE(dangine::parseObjModel(slurp(entry.path()), slurp(mtl), "", m, error));
        int w = 0, h = 0;
        REQUIRE(pngSize(entry.path().parent_path() / (name + ".png"), w, h));
        int bad = 0, edges = 0;
        for (const dangine::ModelPart& part : m.parts) {
            const auto& v = part.mesh.vertices;
            const auto& ix = part.mesh.indices;
            for (std::size_t t = 0; t + 2 < ix.size(); t += 3) {
                for (int k = 0; k < 3; ++k) {
                    const auto& a = v[ix[t + k]];
                    const auto& b = v[ix[t + (k + 1) % 3]];
                    const float world = glm::length(a.position - b.position) * 16.0f;
                    const float texels = std::hypot((a.uv.x - b.uv.x) * w, (a.uv.y - b.uv.y) * h);
                    ++edges;
                    if (std::abs(world - texels) > 0.02f) ++bad;
                }
            }
        }
        CHECK(edges > 0);
        CHECK(bad == 0);
        ++models;
    }
    CHECK(models >= 28);
}
