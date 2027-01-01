// Designs (design.h, docs/engine/designs.md): primitives as a look, saved as JSON.
#include <dangine/design.h>

#include <dangine/components.h>
#include <dangine/core_systems.h>
#include <dangine/files.h>
#include <dangine/primitives.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <set>

namespace dangine::design {

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace {

json vec3(const glm::vec3& v) {
    const auto r = [](float f) { return std::round(f * 1000.0) / 1000.0; }; // millimetres: tidy files
    return json::array({r(v.x), r(v.y), r(v.z)});
}

glm::vec3 vec3(const json& j, const char* key, glm::vec3 fallback) {
    const auto it = j.find(key);
    if (it == j.end() || !it->is_array() || it->size() != 3) return fallback;
    for (const json& c : *it)
        if (!c.is_number()) return fallback;
    return {(*it)[0].get<float>(), (*it)[1].get<float>(), (*it)[2].get<float>()};
}

Shape shapeNamed(const std::string& s) {
    for (int i = 0; i < static_cast<int>(std::size(kShapeNames)); ++i)
        if (s == kShapeNames[i]) return static_cast<Shape>(i);
    return Shape::Box;
}

// The folders a design is written to: next to the executable, and the source tree's assets.
std::vector<fs::path> folders() {
    std::vector<fs::path> dirs = {fs::path(executableDir()) / "assets" / "designs"};
    if (!sourceAssets().empty()) dirs.push_back(sourceAssets() / "designs");
    return dirs;
}

} // namespace

MeshData partMesh(const Part& p) {
    MeshData m;
    switch (p.shape) {
    case Shape::Box: m = prim::box(p.size); break;
    case Shape::Sphere: m = prim::sphere(p.radius, p.height, std::max(p.segments, 3), std::max(p.rings, 1), p.hemisphere); break;
    case Shape::Capsule: m = prim::capsule(p.radius, p.height, std::max(p.segments, 3), std::max(p.rings, 1)); break;
    case Shape::Cylinder:
        m = p.band ? prim::bandedCylinder(p.top, p.middle, p.bottom, p.height, p.middleAt, std::max(p.segments, 3))
                   : prim::cylinder(p.top, p.bottom, p.height, std::max(p.segments, 3));
        break;
    case Shape::Prism: m = prim::prism(p.size, p.leftToRight); break;
    case Shape::Model: return m;
    }
    return p.faceted ? prim::faceted(m) : m;
}

glm::mat4 partMatrix(const Part& p) {
    Transform t;
    t.position = p.position, t.yawDeg = p.yawDeg, t.pitchDeg = p.pitchDeg, t.rollDeg = p.rollDeg, t.scale = p.scale;
    return modelMatrix(t);
}

MeshData mesh(const Design& d) {
    MeshData out;
    for (const Part& p : d.parts) {
        if (p.hidden || p.shape == Shape::Model) continue;
        MeshData m = prim::transformed(partMesh(p), partMatrix(p));
        const auto base = static_cast<std::uint32_t>(out.vertices.size());
        for (Vertex& v : m.vertices) v.color = glm::vec4(p.colour, 1.0f);
        out.vertices.insert(out.vertices.end(), m.vertices.begin(), m.vertices.end());
        for (const std::uint32_t i : m.indices) out.indices.push_back(base + i);
    }
    return out;
}

json toJson(const Design& d) {
    json parts = json::array();
    for (const Part& p : d.parts) {
        json j{{"name", p.name}, {"shape", kShapeNames[static_cast<int>(p.shape)]}};
        switch (p.shape) { // only the params the shape reads
        case Shape::Box: j["size"] = vec3(p.size); break;
        case Shape::Prism: j["size"] = vec3(p.size), j["left_to_right"] = p.leftToRight; break;
        case Shape::Sphere:
            j["radius"] = p.radius, j["height"] = p.height, j["segments"] = p.segments, j["rings"] = p.rings;
            if (p.hemisphere) j["hemisphere"] = true;
            break;
        case Shape::Capsule: j["radius"] = p.radius, j["height"] = p.height, j["segments"] = p.segments, j["rings"] = p.rings; break;
        case Shape::Cylinder:
            j["top"] = p.top, j["bottom"] = p.bottom, j["height"] = p.height, j["segments"] = p.segments;
            if (p.band) j["middle"] = p.middle, j["middle_at"] = p.middleAt;
            break;
        case Shape::Model: j["model"] = p.model; break;
        }
        if (!p.linkName.empty()) j["link"] = {{"folder", p.linkFolder}, {"name", p.linkName}};
        if (p.faceted) j["faceted"] = true;
        j["pos"] = vec3(p.position);
        if (p.yawDeg != 0.0f || p.pitchDeg != 0.0f || p.rollDeg != 0.0f) j["rot"] = vec3({p.pitchDeg, p.yawDeg, p.rollDeg});
        if (p.scale != glm::vec3(1.0f)) j["scale"] = vec3(p.scale);
        j["colour"] = vec3(p.colour);
        if (p.opacity < 1.0f) j["opacity"] = p.opacity;
        if (p.hidden) j["hidden"] = true;
        parts.push_back(std::move(j));
    }
    json refs = json::array();
    for (const Reference& r : d.references) {
        json j{{"source", r.source}, {"folder", r.folder}, {"name", r.name}};
        if (r.yawDeg != 0.0f) j["yaw"] = r.yawDeg;
        if (r.hidden) j["hidden"] = true;
        refs.push_back(std::move(j));
    }
    json out{{"design", 1},
                {"name", d.name},
                {"kind", d.kind},
                {"notes", d.notes},
                {"grid", {{"cells", d.gridCells}}},
                {"parts", std::move(parts)}};
    if (!refs.empty()) out["references"] = std::move(refs);
    return out;
}

bool fromJson(const json& j, Design& out, std::string* error) {
    if (!j.is_object() || !j.contains("parts") || !j["parts"].is_array()) {
        if (error) *error = "not a design (no parts list)";
        return false;
    }
    Design d;
    d.name = j.value("name", std::string());
    d.kind = j.value("kind", std::string("other"));
    d.notes = j.value("notes", std::string());
    if (const auto g = j.find("grid"); g != j.end() && g->is_object()) {
        d.gridCells = std::clamp(g->value("cells", d.gridCells), 1, 256);
    }
    for (const json& pj : j["parts"]) {
        if (!pj.is_object()) continue;
        Part p;
        p.name = pj.value("name", p.name);
        p.shape = shapeNamed(pj.value("shape", std::string("box")));
        p.size = vec3(pj, "size", p.size);
        p.radius = pj.value("radius", p.radius);
        p.height = pj.value("height", p.height);
        p.top = pj.value("top", p.top);
        p.bottom = pj.value("bottom", p.bottom);
        p.band = pj.contains("middle");
        p.middle = pj.value("middle", p.middle);
        p.middleAt = std::clamp(pj.value("middle_at", p.middleAt), 0.0f, 1.0f);
        p.segments = pj.value("segments", p.segments);
        p.rings = pj.value("rings", p.rings);
        p.leftToRight = pj.value("left_to_right", p.leftToRight);
        p.hemisphere = pj.value("hemisphere", false);
        p.faceted = pj.value("faceted", false);
        p.model = pj.value("model", std::string());
        if (const auto link = pj.find("link"); link != pj.end() && link->is_object())
            p.linkFolder = link->value("folder", std::string()), p.linkName = link->value("name", std::string());
        p.position = vec3(pj, "pos", p.position);
        const glm::vec3 rot = vec3(pj, "rot", glm::vec3(0.0f)); // pitch, yaw, roll
        p.pitchDeg = rot.x, p.yawDeg = rot.y, p.rollDeg = rot.z;
        p.scale = vec3(pj, "scale", p.scale);
        p.colour = vec3(pj, "colour", p.colour);
        p.opacity = std::clamp(pj.value("opacity", 1.0f), 0.0f, 1.0f);
        p.hidden = pj.value("hidden", false);
        d.parts.push_back(std::move(p));
    }
    if (const auto refs = j.find("references"); refs != j.end() && refs->is_array())
        for (const json& rj : *refs) {
            if (!rj.is_object() || !rj.contains("name")) continue;
            d.references.push_back({rj.value("source", std::string("prefab")), rj.value("folder", std::string()), rj.value("name", std::string()),
                                    rj.value("yaw", 0.0f), rj.value("hidden", false)});
        }
    out = std::move(d);
    return true;
}

bool validName(const std::string& name) {
    if (name.empty() || name.size() > 64) return false;
    return std::all_of(name.begin(), name.end(), [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-'; });
}

std::vector<std::string> list() {
    std::set<std::string> names;
    for (const fs::path& dir : folders()) {
        std::error_code ec;
        for (const fs::directory_entry& e : fs::directory_iterator(dir, ec))
            if (e.is_regular_file() && e.path().extension() == ".json") names.insert(e.path().stem().string());
    }
    return {names.begin(), names.end()};
}

bool load(const std::string& name, Design& out, std::string* error) {
    if (!validName(name)) {
        if (error) *error = "design names use a-z, 0-9, _ and -";
        return false;
    }
    for (const fs::path& dir : folders()) { // the copy next to the executable first: it is the one the game reads
        std::ifstream f(dir / (name + ".json"));
        if (!f) continue;
        const json j = json::parse(f, nullptr, false);
        if (!fromJson(j, out, error)) return false;
        if (out.name.empty()) out.name = name;
        return true;
    }
    if (error) *error = "no design named " + name;
    return false;
}

bool save(const std::string& name, const Design& design, std::string* error) {
    if (!validName(name)) {
        if (error) *error = "design names use a-z, 0-9, _ and -";
        return false;
    }
    Design named = design;
    named.name = name;
    const std::string text = toJson(named).dump(2) + "\n";
    bool any = false;
    for (const fs::path& dir : folders()) {
        std::error_code ec;
        fs::create_directories(dir, ec);
        std::ofstream f(dir / (name + ".json"), std::ios::binary);
        if (!f) continue;
        f << text;
        any = any || f.good();
    }
    if (!any && error) *error = "could not write designs/" + name + ".json";
    return any;
}

} // namespace dangine::design
