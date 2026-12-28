#include <dangine/particles/effect.h>

#include <dangine/files.h>
#include <dangine/log.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <format>
#include <map>
#include <sstream>

namespace dangine::particles {

namespace fs = std::filesystem;
using json = nlohmann::json;

float Curve::at(float t) const {
    if (keys.empty()) return 1.0f;
    if (t <= keys.front().x) return keys.front().y;
    for (std::size_t i = 1; i < keys.size(); ++i) {
        if (t <= keys[i].x) {
            const glm::vec2 a = keys[i - 1], b = keys[i];
            const float span = b.x - a.x;
            return span > 1e-6f ? a.y + (b.y - a.y) * (t - a.x) / span : b.y;
        }
    }
    return keys.back().y;
}

glm::vec4 Gradient::at(float t) const {
    if (keys.empty()) return glm::vec4(1.0f);
    if (t <= keys.front().t) return keys.front().colour;
    for (std::size_t i = 1; i < keys.size(); ++i) {
        if (t <= keys[i].t) {
            const Key &a = keys[i - 1], &b = keys[i];
            const float span = b.t - a.t;
            return span > 1e-6f ? a.colour + (b.colour - a.colour) * ((t - a.t) / span) : b.colour;
        }
    }
    return keys.back().colour;
}

namespace {
const char* shapeName(EmitShape s) { return s == EmitShape::Sphere ? "sphere" : s == EmitShape::Disc ? "disc" : "point"; }
EmitShape shapeOf(const std::string& s) { return s == "sphere" ? EmitShape::Sphere : s == "disc" ? EmitShape::Disc : EmitShape::Point; }
json vec(const glm::vec3& v) { return json::array({v.x, v.y, v.z}); }
json vec(const glm::vec4& v) { return json::array({v.x, v.y, v.z, v.w}); }
glm::vec3 vec3Of(const json& j, glm::vec3 fallback) {
    return j.is_array() && j.size() == 3 ? glm::vec3(j[0].get<float>(), j[1].get<float>(), j[2].get<float>()) : fallback;
}
glm::vec4 vec4Of(const json& j, glm::vec4 fallback) {
    return j.is_array() && j.size() == 4 ? glm::vec4(j[0].get<float>(), j[1].get<float>(), j[2].get<float>(), j[3].get<float>()) : fallback;
}
} // namespace

std::string effectToJson(const EffectSpec& effect) {
    json emitters = json::array();
    for (const EmitterSpec& e : effect.emitters) {
        json size = json::array(), colour = json::array();
        for (const glm::vec2& k : e.sizeCurve.keys) size.push_back(json::array({k.x, k.y}));
        for (const Gradient::Key& k : e.colour.keys) colour.push_back({{"t", k.t}, {"colour", vec(k.colour)}});
        emitters.push_back({{"name", e.name}, {"rate", e.rate}, {"burst", e.burst}, {"shape", shapeName(e.shape)}, {"radius", e.radius},
                            {"surface", e.surface}, {"direction", vec(e.direction)}, {"spread", e.spread}, {"speed", {e.speedMin, e.speedMax}},
                            {"inherit", e.inherit}, {"orbit", {e.orbitMin, e.orbitMax}}, {"life", {e.lifeMin, e.lifeMax}}, {"gravity", e.gravity},
                            {"drag", e.drag}, {"size", e.size}, {"size_curve", size}, {"colour", colour}, {"fade_from", e.fadeFrom},
                            {"trail_time", e.trailTime}, {"trail_size", e.trailSize}, {"trail_colour", vec(e.trailColour)}});
    }
    return json({{"name", effect.name}, {"duration", effect.duration}, {"emitters", emitters}}).dump(2) + "\n";
}

bool effectFromJson(std::string_view text, EffectSpec& out, std::string& error) {
    const json j = json::parse(text, nullptr, false);
    if (j.is_discarded() || !j.is_object()) return error = "not a JSON object", false;
    try {
        EffectSpec fx;
        fx.name = j.value("name", std::string());
        fx.duration = j.value("duration", 0.0f);
        for (const json& je : j.value("emitters", json::array())) {
            EmitterSpec e;
            const auto pair = [&](const char* key, float& a, float& b) {
                if (const auto it = je.find(key); it != je.end() && it->is_array() && it->size() == 2) a = (*it)[0].get<float>(), b = (*it)[1].get<float>();
            };
            e.name = je.value("name", e.name);
            e.rate = je.value("rate", e.rate);
            e.burst = je.value("burst", e.burst);
            e.shape = shapeOf(je.value("shape", std::string("point")));
            e.radius = je.value("radius", e.radius);
            e.surface = je.value("surface", e.surface);
            e.direction = vec3Of(je.value("direction", json()), e.direction);
            e.spread = je.value("spread", e.spread);
            pair("speed", e.speedMin, e.speedMax);
            e.inherit = je.value("inherit", e.inherit);
            pair("orbit", e.orbitMin, e.orbitMax);
            pair("life", e.lifeMin, e.lifeMax);
            e.gravity = je.value("gravity", e.gravity);
            e.drag = je.value("drag", e.drag);
            e.size = je.value("size", e.size);
            for (const json& k : je.value("size_curve", json::array()))
                if (k.is_array() && k.size() == 2) e.sizeCurve.keys.emplace_back(k[0].get<float>(), k[1].get<float>());
            for (const json& k : je.value("colour", json::array()))
                e.colour.keys.push_back({k.value("t", 0.0f), vec4Of(k.value("colour", json()), glm::vec4(1.0f))});
            std::sort(e.sizeCurve.keys.begin(), e.sizeCurve.keys.end(), [](const glm::vec2& a, const glm::vec2& b) { return a.x < b.x; });
            std::sort(e.colour.keys.begin(), e.colour.keys.end(), [](const Gradient::Key& a, const Gradient::Key& b) { return a.t < b.t; });
            e.fadeFrom = je.value("fade_from", e.fadeFrom);
            e.trailTime = je.value("trail_time", e.trailTime);
            e.trailSize = je.value("trail_size", e.trailSize);
            e.trailColour = vec4Of(je.value("trail_colour", json()), e.trailColour);
            fx.emitters.push_back(std::move(e));
        }
        out = std::move(fx);
        return true;
    } catch (const json::exception& ex) {
        error = ex.what();
        return false;
    }
}

namespace {
fs::path exeDir() { return fs::path(executableDir()) / "assets" / "effects"; }
fs::path sourceDir() { return sourceAssets().empty() ? fs::path() : sourceAssets() / "effects"; }
fs::path effectsDir() {
    std::error_code ec;
    const fs::path source = sourceDir();
    return !source.empty() && fs::is_directory(source, ec) ? source : exeDir();
}

struct Entry {
    EffectPtr effect;
    bool failed = false;
};
struct Store {
    std::map<std::string, Entry, std::less<>> loaded;
    std::uint64_t version = 1;
};
Store& store() {
    static Store s;
    return s;
}

bool loadFile(std::string_view name, Entry& e, std::string& message) {
    const fs::path path = effectsDir() / (std::string(name) + ".json");
    std::ifstream in(path, std::ios::binary);
    if (!in) return e.failed = true, message = std::format("no effect file {}", path.string()), false;
    std::stringstream text;
    text << in.rdbuf();
    EffectSpec fx;
    std::string error;
    if (!effectFromJson(text.str(), fx, error)) return e.failed = true, message = std::format("{}: {}", path.filename().string(), error), false;
    fx.name = std::string(name);
    e.effect = std::make_shared<const EffectSpec>(std::move(fx));
    e.failed = false;
    message = std::format("loaded {}", path.filename().string());
    return true;
}
} // namespace

std::vector<std::string> effectNames() {
    std::vector<std::string> out;
    std::error_code ec;
    for (const fs::directory_entry& f : fs::directory_iterator(effectsDir(), ec))
        if (f.is_regular_file() && f.path().extension() == ".json") out.push_back(f.path().stem().string());
    for (const auto& [name, e] : store().loaded) // made in the studio, not saved yet
        if (e.effect && std::find(out.begin(), out.end(), name) == out.end()) out.push_back(name);
    std::sort(out.begin(), out.end());
    return out;
}

EffectPtr effect(std::string_view name) {
    if (name.empty()) return nullptr;
    Store& s = store();
    auto it = s.loaded.find(name);
    if (it == s.loaded.end()) {
        Entry e;
        std::string message;
        if (!loadFile(name, e, message)) log::warn("effects: {}", message);
        it = s.loaded.emplace(std::string(name), std::move(e)).first;
    }
    return it->second.effect;
}

void setEffect(const EffectSpec& effect) {
    Store& s = store();
    s.loaded[effect.name] = {std::make_shared<const EffectSpec>(effect), false};
    ++s.version;
}

bool saveEffect(std::string_view name, std::string& message) {
    const EffectPtr fx = effect(name);
    if (!fx) return message = std::format("no effect '{}'", name), false;
    const std::string text = effectToJson(*fx);
    std::vector<fs::path> targets;
    if (const fs::path source = sourceDir(); !source.empty()) targets.push_back(source);
    targets.push_back(exeDir());
    std::error_code ec;
    for (const fs::path& dir : targets) {
        fs::create_directories(dir, ec);
        std::ofstream out(dir / (std::string(name) + ".json"), std::ios::binary);
        if (!(out << text)) return message = std::format("could not write {}", (dir / name).string()), false;
    }
    message = std::format("saved {}.json", name);
    return true;
}

bool reloadEffect(std::string_view name, std::string& message) {
    Store& s = store();
    Entry e;
    const bool ok = loadFile(name, e, message);
    s.loaded[std::string(name)] = std::move(e);
    ++s.version;
    return ok;
}

std::uint64_t effectsVersion() { return store().version; }

} // namespace dangine::particles
