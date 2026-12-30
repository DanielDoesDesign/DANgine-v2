#include <dangine/water_prefabs.h>

#include <dangine/components.h>
#include <dangine/prefabs.h>
#include <dangine/primitives.h>
#include <dangine/scene.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cstdio>
#include <format>
#include <map>
#include <span>
#include <string>
#include <string_view>

namespace dangine {

namespace {

constexpr std::string_view kWater = "water";
constexpr glm::vec3 kColour{0.0f, 0.224f, 0.749f}; // Riverlands' river (its StandardMaterial3D)
constexpr float kOpacity = 0.6f;

constexpr std::array<ParamSpec, 4> kParams{{
    {"size", ParamKind::Text, "10 10", "metres across: x z (centred on its position, the surface)"},
    {"depth", ParamKind::Text, "1", "metres down from the surface"},
    {"colour", ParamKind::Text, "0 0.224 0.749", "r g b, 0 to 1"},
    {"opacity", ParamKind::Text, "0.6", "0 clear to 1 solid"},
}};

// Text or a number, as the editor's param fields write them.
float number(const nlohmann::json& entry, const char* key, float fallback) {
    const auto it = entry.find(key);
    if (it == entry.end()) return fallback;
    if (it->is_number()) return it->get<float>();
    float v = fallback;
    if (it->is_string() && std::sscanf(it->get<std::string>().c_str(), "%f", &v) == 1) return v;
    return fallback;
}

// "a b" or "a b c" (or an array), else the fallback's.
template <int N> glm::vec<N, float> numbers(const nlohmann::json& entry, const char* key, glm::vec<N, float> fallback) {
    const auto it = entry.find(key);
    if (it == entry.end()) return fallback;
    glm::vec<N, float> v = fallback;
    if (it->is_array() && it->size() == N) {
        for (int i = 0; i < N; ++i) v[i] = (*it)[static_cast<std::size_t>(i)].get<float>();
        return v;
    }
    if (!it->is_string()) return fallback;
    const std::string s = it->get<std::string>();
    if constexpr (N == 2) return std::sscanf(s.c_str(), "%f %f", &v.x, &v.y) == 2 ? v : fallback;
    else return std::sscanf(s.c_str(), "%f %f %f", &v.x, &v.y, &v.z) == 3 ? v : fallback;
}

// The volume's mesh: `size` across, its top face at y 0 and `depth` below, uploaded once per size.
Draw3D volume(Renderer& r, glm::vec2 size, float depth) {
    static std::map<std::string, Draw3D> cache;
    size = glm::max(size, glm::vec2(0.1f));
    depth = std::max(depth, 0.02f);
    const std::string key = std::format("{:.2f} {:.2f} {:.2f}", size.x, size.y, depth);
    if (auto it = cache.find(key); it != cache.end()) return it->second;
    MeshData mesh = prim::box({size.x, depth, size.y});
    for (Vertex& v : mesh.vertices) v.position.y -= depth * 0.5f;
    return cache[key] = prim::draw3D(r, mesh);
}

void dress(Scene& s, EntityId e, const WaterVolume& w, glm::vec3 colour, float opacity) {
    s.registry.add<WaterVolume>(e, w);
    if (!s.renderer) return;
    Draw3D d = volume(*s.renderer, w.size, w.depth);
    d.colour = colour;
    d.opacity = std::clamp(opacity, 0.05f, 1.0f); // alpha blended (WorldStage::drawMeshBlended)
    s.registry.add<Draw3D>(e, d);
}

} // namespace

void addWaterPrefabs(Scene& scene) {
    Scene* s = &scene;
    PrefabRegistry& p = scene.prefabs;
    p.engineOwned.push_back(kWater);
    p.names = [prev = std::move(p.names)]() -> const std::vector<std::string_view>& {
        static std::vector<std::string_view> all;
        all = prev ? prev() : std::vector<std::string_view>();
        all.push_back(kWater);
        return all;
    };
    p.spawn = [s, prev = std::move(p.spawn)](std::string_view kind, const glm::vec3& at, float yawDeg) {
        if (kind != kWater) return prev ? prev(kind, at, yawDeg) : kNoEntity;
        const EntityId e = s->registry.create();
        s->registry.add<Name>(e, {std::string(kind)});
        s->registry.add<Transform>(e, {.position = at, .yawDeg = yawDeg});
        s->registry.add<PickBox>(e, {{-0.5f, -0.25f, -0.5f}, {0.5f, 0.1f, 0.5f}}); // a handle at the centre, not the whole surface
        dress(*s, e, WaterVolume{}, kColour, kOpacity);
        return e;
    };
    p.look = [prev = std::move(p.look)](std::string_view kind) {
        if (kind != kWater) return prev ? prev(kind) : PrefabLook{};
        const WaterVolume w;
        return PrefabLook{{{.kind = PrefabLook::Kind::Shape, .size = {w.size.x, w.depth, w.size.y}, .offset = {0.0f, -w.depth, 0.0f}, .colour = kColour}}};
    };
    p.group = [prev = std::move(p.group)](std::string_view kind) {
        if (kind == kWater) return std::string_view("Environment");
        return prev ? prev(kind) : std::string_view();
    };
    p.params = [prev = std::move(p.params)](std::string_view kind) -> std::span<const ParamSpec> {
        if (kind == kWater) return kParams;
        return prev ? prev(kind) : std::span<const ParamSpec>();
    };
    // Its size, depth, colour and opacity from the level entry (live from the editor's Properties).
    scene.levelHooks.entityParams = [prev = std::move(scene.levelHooks.entityParams)](Scene& sc, EntityId e, const nlohmann::json& entry, int index) {
        if (prev) prev(sc, e, entry, index);
        if (entry.value("type", std::string()) != kWater || !sc.registry.has<WaterVolume>(e)) return;
        const WaterVolume w{numbers<2>(entry, "size", glm::vec2(10.0f)), number(entry, "depth", 1.0f)};
        sc.registry.remove<WaterVolume>(e);
        if (sc.registry.has<Draw3D>(e)) sc.registry.remove<Draw3D>(e);
        dress(sc, e, w, numbers<3>(entry, "colour", kColour), number(entry, "opacity", kOpacity));
    };
}

} // namespace dangine
