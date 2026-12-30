#include <dangine/light_prefabs.h>

#include <dangine/components.h>
#include <dangine/draw.h>
#include <dangine/level_pos.h>
#include <dangine/math.h>
#include <dangine/prefabs.h>
#include <dangine/scene.h>
#include <dangine/scene_node.h>

#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <nlohmann/json.hpp>

#include <array>
#include <cmath>
#include <span>
#include <string>
#include <string_view>

namespace dangine {

namespace {

constexpr std::string_view kPoint = "point_light", kSpot = "spot_light";

// A light shines from its own position (x, y, z). Older level files (level_pos.h) stood it on the
// floor and raised it by a "height" param, 1.4 m (point) or 3 m (spot) without one: still read there,
// and folded into "pos" y when the editor upgrades the file (liftParam).
constexpr float kOldPointHeight = 1.4f, kOldSpotHeight = 3.0f;

constexpr std::array<ParamSpec, 4> kPointParams{{
    {"color", ParamKind::Text, "1.4 0.85 0.4", "the light's colour: r g b (above 1 is brighter)"},
    {"radius", ParamKind::Text, "8", "metres to where it fades to nothing"},
    {"intensity", ParamKind::Text, "1", "how strong"},
    {"night", ParamKind::Text, "false", "true: only as the day/night cycle's daylight goes"},
}};
constexpr std::array<ParamSpec, 7> kSpotParams{{
    {"color", ParamKind::Text, "1 0.95 0.8", "the light's colour: r g b (above 1 is brighter)"},
    {"radius", ParamKind::Text, "12", "metres to where it fades to nothing"},
    {"intensity", ParamKind::Text, "1.5", "how strong"},
    {"pitch", ParamKind::Text, "60", "degrees below the horizontal it points (90 straight down); its yaw turns it"},
    {"cone", ParamKind::Text, "25", "the cone's half angle, degrees"},
    {"softness", ParamKind::Text, "0.4", "the share of the cone's edge that fades"},
    {"night", ParamKind::Text, "false", "true: only as the day/night cycle's daylight goes"},
}};

bool isLight(std::string_view kind) { return kind == kPoint || kind == kSpot; }

// A number from the entry, written as a number or as text (the editor's param fields).
float number(const nlohmann::json& entry, const char* key, float fallback) {
    const auto it = entry.find(key);
    if (it == entry.end()) return fallback;
    if (it->is_number()) return it->get<float>();
    if (it->is_string()) {
        try {
            return std::stof(it->get<std::string>());
        } catch (...) {
        }
    }
    return fallback;
}

glm::vec3 colour(const nlohmann::json& entry, glm::vec3 fallback) {
    const auto it = entry.find("color");
    if (it == entry.end()) return fallback;
    if (it->is_array() && it->size() == 3) return {(*it)[0].get<float>(), (*it)[1].get<float>(), (*it)[2].get<float>()};
    if (it->is_string()) {
        glm::vec3 c = fallback;
        if (std::sscanf(it->get<std::string>().c_str(), "%f %f %f", &c.x, &c.y, &c.z) == 3) return c;
    }
    return fallback;
}

bool flag(const nlohmann::json& entry, const char* key) {
    const auto it = entry.find(key);
    return it != entry.end() && ((it->is_boolean() && it->get<bool>()) || (it->is_string() && it->get<std::string>() == "true"));
}

} // namespace

void addLightPrefabs(Scene& scene) {
    Scene* s = &scene;
    PrefabRegistry& p = scene.prefabs;
    p.engineOwned.push_back(kPoint);
    p.engineOwned.push_back(kSpot);
    p.names = [prev = std::move(p.names)]() -> const std::vector<std::string_view>& {
        static std::vector<std::string_view> all;
        all = prev ? prev() : std::vector<std::string_view>();
        all.push_back(kPoint);
        all.push_back(kSpot);
        return all;
    };
    p.spawn = [s, prev = std::move(p.spawn)](std::string_view kind, const glm::vec3& at, float yawDeg) {
        if (!isLight(kind)) return prev ? prev(kind, at, yawDeg) : kNoEntity;
        const EntityId e = s->registry.create();
        s->registry.add<Name>(e, {std::string(kind)});
        s->registry.add<Transform>(e, {.position = at, .yawDeg = yawDeg});
        LightSource l;
        l.height = 0.0f; // it shines from where it is
        if (kind == kSpot) l = {.color = {1.0f, 0.95f, 0.8f}, .radius = 12.0f, .height = 0.0f, .kind = LightKind::Spot, .intensity = 1.5f, .pitchDeg = 60.0f, .coneDeg = 25.0f, .softness = 0.4f};
        s->registry.add<LightSource>(e, l);
        return e;
    };
    p.look = [prev = std::move(p.look)](std::string_view kind) {
        if (!isLight(kind)) return prev ? prev(kind) : PrefabLook{};
        return PrefabLook{{{.kind = PrefabLook::Kind::Lamp, .colour = kind == kSpot ? glm::vec3(1.0f, 0.95f, 0.8f) : glm::vec3(1.4f, 0.85f, 0.4f)}}};
    };
    p.group = [prev = std::move(p.group)](std::string_view kind) {
        if (isLight(kind)) return std::string_view("Lights");
        return prev ? prev(kind) : std::string_view();
    };
    p.params = [prev = std::move(p.params)](std::string_view kind) -> std::span<const ParamSpec> {
        if (kind == kPoint) return kPointParams;
        if (kind == kSpot) return kSpotParams;
        return prev ? prev(kind) : std::span<const ParamSpec>();
    };
    p.liftParam = [prev = std::move(p.liftParam)](std::string_view kind, const nlohmann::json& entry) -> std::pair<std::string, float> {
        if (!isLight(kind)) return prev ? prev(kind, entry) : std::pair<std::string, float>{};
        return {"height", number(entry, "height", kind == kSpot ? kOldSpotHeight : kOldPointHeight)};
    };
    // The light's settings from its level entry.
    scene.levelHooks.entityParams = [prev = std::move(scene.levelHooks.entityParams)](Scene& sc, EntityId e, const nlohmann::json& entry, int index) {
        if (prev) prev(sc, e, entry, index);
        LightSource* l = sc.registry.get<LightSource>(e);
        if (!l || !isLight(entry.value("type", std::string()))) return;
        l->color = colour(entry, l->color);
        l->radius = number(entry, "radius", l->radius);
        l->intensity = number(entry, "intensity", l->intensity);
        if (sc.world.format < kLevelFormat) // an older file: raised above the floor (see kOldPointHeight)
            l->height = number(entry, "height", l->kind == LightKind::Spot ? kOldSpotHeight : kOldPointHeight);
        l->pitchDeg = number(entry, "pitch", l->pitchDeg);
        l->coneDeg = number(entry, "cone", l->coneDeg);
        l->softness = number(entry, "softness", l->softness);
        l->nightOnly = flag(entry, "night");
    };
}

void drawLightMarks(Scene& scene) {
    scene.registry.each<LightSource, Transform>([&](EntityId e, LightSource& l, Transform& t) {
        const glm::vec3 at = worldPosition(scene, e) + glm::vec3(0.0f, l.height, 0.0f);
        const draw::Style style{glm::vec4(glm::min(l.color, glm::vec3(1.0f)), 1.0f)};
        draw::cross(at, 0.3f, style);
        draw::line(at, worldPosition(scene, e), {style.colour, true}); // down to where it stands
        if (l.kind == LightKind::Spot) {
            const glm::vec2 h = math::headingDir(t.yawDeg);
            const float p = glm::radians(l.pitchDeg);
            draw::arrow(at, at + glm::vec3(h.x * std::cos(p), -std::sin(p), h.y * std::cos(p)) * 1.5f, style);
        } else {
            draw::circle(worldPosition(scene, e), l.radius, {style.colour, true}, 32);
        }
    });
}

} // namespace dangine
