// The bridge anchors (game/sandbox/src/bridges.h) match the models: each stands on a collider
// floor at its height with room overhead for the player, using the colliders the game makes
// (addModelColliders: every cube at least a step tall).
#include "bridges.h"

#include <dangine/model.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace {

std::string slurpFile(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

} // namespace

TEST_CASE("bridges: anchors stand on the floor with headroom") {
    const std::filesystem::path dir = std::filesystem::path(DANGINE_SOURCE_DIR) / "game/sandbox/assets/models/bb";
    for (const BridgeAnchors& bridge : kBridges) {
        const std::string name(bridge.prefab);
        CAPTURE(name);
        dangine::ObjModel m;
        std::string error;
        REQUIRE(dangine::parseObjModel(slurpFile(dir / (name + ".obj")), slurpFile(dir / (name + ".mtl")), "", m, error));
        for (const glm::vec3& a : {bridge.outer, bridge.swap, bridge.inner}) {
            CAPTURE(a.x);
            CAPTURE(a.z);
            float floor = -1e9f;
            bool blocked = false;
            for (const dangine::ObjObject& o : m.objects) {
                if (o.boundsMax.y - o.boundsMin.y < 0.25f) continue;
                // The player's box (0.3 m half width, 1.75 m tall), a little inside the opening planes.
                const float x = a.x, z = a.z + (a.z > 4.9f ? -0.35f : a.z < -4.9f ? 0.35f : 0.0f);
                if (x + 0.3f <= o.boundsMin.x || x - 0.3f >= o.boundsMax.x || z + 0.3f <= o.boundsMin.z || z - 0.3f >= o.boundsMax.z) continue;
                if (o.boundsMax.y <= a.y + 0.01f) floor = std::max(floor, o.boundsMax.y);
                else if (o.boundsMax.y > a.y + 0.25f && o.boundsMin.y < a.y + 2.0f) blocked = true; // not a step, not overhead
            }
            CHECK(floor == doctest::Approx(a.y));
            CHECK_FALSE(blocked);
        }
    }
}
