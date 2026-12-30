#include <dangine/primitive_prefabs.h>

#include <dangine/components.h>
#include <dangine/prefabs.h>
#include <dangine/primitives.h>
#include <dangine/scene.h>

#include <nlohmann/json.hpp>

#include <array>
#include <cstdio>
#include <format>
#include <map>
#include <span>
#include <string>
#include <utility>

namespace dangine {

namespace {

constexpr std::array<std::string_view, 4> kKinds = {"box", "sphere", "cylinder", "ramp"};

constexpr std::array<ParamSpec, 2> kParams{{
    {"size", ParamKind::Text, "1 1 1", "metres: x y z (a sphere's and a cylinder's width is x)"},
    {"colour", ParamKind::Text, "0.8 0.8 0.8", "r g b, 0 to 1"},
}};

bool isPrimitive(std::string_view kind) { return std::ranges::find(kKinds, kind) != kKinds.end(); }

// "1 2 3" (or [1, 2, 3]) from the entry, else the fallback.
glm::vec3 triple(const nlohmann::json& entry, const char* key, glm::vec3 fallback) {
    const auto it = entry.find(key);
    if (it == entry.end()) return fallback;
    if (it->is_array() && it->size() == 3) return {(*it)[0].get<float>(), (*it)[1].get<float>(), (*it)[2].get<float>()};
    glm::vec3 v = fallback;
    if (it->is_string() && std::sscanf(it->get<std::string>().c_str(), "%f %f %f", &v.x, &v.y, &v.z) == 3) return v;
    return fallback;
}

} // namespace

// primitives.h centres them: lifted to stand on y 0.
Draw3D primitiveShape(Renderer& r, std::string_view kind, glm::vec3 size) {
    static std::map<std::string, Draw3D> cache;
    size = glm::max(size, glm::vec3(0.01f));
    const std::string key = std::format("{} {:.3f} {:.3f} {:.3f}", kind, size.x, size.y, size.z);
    if (auto it = cache.find(key); it != cache.end()) return it->second;
    MeshData mesh = kind == "sphere"     ? prim::sphere(size.x * 0.5f, size.y)
                    : kind == "cylinder" ? prim::cylinder(size.x * 0.5f, size.x * 0.5f, size.y)
                    : kind == "ramp"     ? prim::prism(size, 0.0f)
                                         : prim::box(size);
    for (Vertex& v : mesh.vertices) v.position.y += size.y * 0.5f;
    return cache[key] = prim::draw3D(r, mesh);
}

namespace {

void dress(Scene& s, EntityId e, std::string_view kind, glm::vec3 size, glm::vec3 colour) {
    if (!s.renderer) return;
    Draw3D d = primitiveShape(*s.renderer, kind, size);
    d.colour = colour;
    s.registry.add<Draw3D>(e, d);
}

} // namespace

void addPrimitivePrefabs(Scene& scene) {
    Scene* s = &scene;
    PrefabRegistry& p = scene.prefabs;
    for (std::string_view k : kKinds) p.engineOwned.push_back(k);
    p.names = [prev = std::move(p.names)]() -> const std::vector<std::string_view>& {
        static std::vector<std::string_view> all;
        all = prev ? prev() : std::vector<std::string_view>();
        all.insert(all.end(), kKinds.begin(), kKinds.end());
        return all;
    };
    p.spawn = [s, prev = std::move(p.spawn)](std::string_view kind, const glm::vec3& at, float yawDeg) {
        if (!isPrimitive(kind)) return prev ? prev(kind, at, yawDeg) : kNoEntity;
        const EntityId e = s->registry.create();
        s->registry.add<Name>(e, {std::string(kind)});
        s->registry.add<Transform>(e, {.position = at, .yawDeg = yawDeg});
        dress(*s, e, kind, glm::vec3(1.0f), glm::vec3(0.8f));
        return e;
    };
    p.look = [prev = std::move(p.look)](std::string_view kind) {
        if (!isPrimitive(kind)) return prev ? prev(kind) : PrefabLook{};
        return PrefabLook{{{.kind = PrefabLook::Kind::Shape, .shape = std::string(kind), .colour = glm::vec3(0.8f)}}};
    };
    p.group = [prev = std::move(p.group)](std::string_view kind) {
        if (isPrimitive(kind)) return std::string_view("Primitives");
        return prev ? prev(kind) : std::string_view();
    };
    p.params = [prev = std::move(p.params)](std::string_view kind) -> std::span<const ParamSpec> {
        if (isPrimitive(kind)) return kParams;
        return prev ? prev(kind) : std::span<const ParamSpec>();
    };
    scene.levelHooks.entityParams = [prev = std::move(scene.levelHooks.entityParams)](Scene& sc, EntityId e, const nlohmann::json& entry, int index) {
        if (prev) prev(sc, e, entry, index);
        const std::string kind = entry.value("type", std::string());
        if (!isPrimitive(kind) || !sc.registry.has<Draw3D>(e)) return;
        dress(sc, e, kind, triple(entry, "size", glm::vec3(1.0f)), triple(entry, "colour", glm::vec3(0.8f)));
    };
}

} // namespace dangine
