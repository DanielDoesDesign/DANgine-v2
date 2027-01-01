#include "guns/gun_file.h"

#include <dangine/files.h>

#include <nlohmann/json.hpp>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <vector>

namespace squadfare {

namespace fs = std::filesystem;
using json = nlohmann::ordered_json; // keys kept in the order the file has them
using namespace dangine;

namespace {

// Where gun files live: next to the executable (read first: the game's copy), and the source tree's.
std::vector<fs::path> folders() {
    std::vector<fs::path> dirs = {fs::path(executableDir()) / "assets" / "guns"};
    if (!sourceAssets().empty()) dirs.push_back(sourceAssets() / "guns");
    return dirs;
}

json vec3(const glm::vec3& v) {
    const auto r = [](float f) { return std::round(f * 10000.0) / 10000.0; }; // a tenth of a millimetre
    return json::array({r(v.x), r(v.y), r(v.z)});
}

glm::vec3 vec3(const json& j, const char* key, glm::vec3 fallback) {
    const auto it = j.find(key);
    if (it == j.end() || !it->is_array() || it->size() != 3) return fallback;
    for (const json& c : *it)
        if (!c.is_number()) return fallback;
    return {(*it)[0].get<float>(), (*it)[1].get<float>(), (*it)[2].get<float>()};
}

json pointJson(const GunPoint& p) {
    json j{{"pos", vec3(p.position)}};
    if (p.pitchDeg != 0.0f || p.yawDeg != 0.0f || p.rollDeg != 0.0f) j["rot"] = vec3({p.pitchDeg, p.yawDeg, p.rollDeg});
    return j;
}

GunPoint pointFrom(const json& j, const char* key) {
    GunPoint p;
    const auto it = j.find(key);
    if (it == j.end() || !it->is_object()) return p;
    p.position = vec3(*it, "pos", p.position);
    const glm::vec3 rot = vec3(*it, "rot", glm::vec3(0.0f));
    p.pitchDeg = rot.x, p.yawDeg = rot.y, p.rollDeg = rot.z;
    return p;
}

} // namespace

bool loadGunFile(const std::string& id, GunFile& out, std::string* error) {
    for (const fs::path& dir : folders()) {
        std::ifstream f(dir / (id + ".json"));
        if (!f) continue;
        const json j = json::parse(f, nullptr, false);
        if (!j.is_object()) {
            if (error) *error = std::string("guns/") + id + ".json does not parse";
            return false;
        }
        GunFile g;
        g.id = j.value("id", id);
        g.model = j.value("model", std::string());
        g.scale = j.value("scale", 1.0f);
        g.projectile = j.value("projectile", std::string());
        g.grip = pointFrom(j, "grip");
        g.muzzle = pointFrom(j, "muzzle");
        g.muzzleEffect = j.value("muzzle_effect", std::string());
        out = std::move(g);
        return true;
    }
    if (error) *error = "no file guns/" + id + ".json";
    return false;
}

bool saveGunFile(const GunFile& g, std::string* error) {
    bool any = false;
    for (const fs::path& dir : folders()) {
        std::error_code ec;
        fs::create_directories(dir, ec);
        // The file as it is, its look and links set: what else it holds (the gun_aim table's "aim"
        // section, data_tables.h's bindTableToFiles) stays.
        json j = json::object();
        if (std::ifstream in(dir / (g.id + ".json")); in) j = json::parse(in, nullptr, false);
        if (!j.is_object()) j = json::object();
        j["gun"] = 1, j["id"] = g.id, j["model"] = g.model, j["scale"] = std::round(g.scale * 1000.0) / 1000.0;
        j["projectile"] = g.projectile, j["grip"] = pointJson(g.grip), j["muzzle"] = pointJson(g.muzzle), j["muzzle_effect"] = g.muzzleEffect;
        std::ofstream f(dir / (g.id + ".json"));
        if (!f) continue;
        f << j.dump(2) << '\n';
        any = true;
    }
    if (!any && error) *error = "could not write guns/" + g.id + ".json";
    return any;
}

} // namespace squadfare
