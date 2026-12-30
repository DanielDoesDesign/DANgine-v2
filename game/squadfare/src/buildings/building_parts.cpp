#include "buildings/building_parts.h"

#include <dangine/components.h>
#include <dangine/primitives.h>
#include <dangine/scene.h>
#include <dangine/scene_node.h>

#include <format>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace squadfare {

using namespace dangine;

namespace {

enum class Shape { Box, Sphere, Hemisphere, Capsule, Cylinder, Crystal, Rock };

// One shape of a source scene: its mesh's sizes (Godot's), centre, turn and colour.
struct Part {
    Shape shape;
    glm::vec3 a{1.0f};      // box: size. sphere, crystal, rock: radius, height. capsule: radius, height. cylinder: top, bottom, height
    glm::vec3 at{0.0f};     // the node's origin in the scene
    float yawDeg = 0.0f, pitchDeg = 0.0f;
    glm::vec3 colour{1.0f};
    bool team = false;      // no colour in the source (Godot's white): the team's colour
    float opacity = 1.0f;   // see-through parts, alpha blended (the station's glass)
    bool pivot = false;     // on the scene's Pivot node (`at` still in the scene): turns with it
};

struct Look {
    float scale = 1.0f; // the scene's own group scale times the maps' instance scale
    std::vector<Part> parts;
    glm::vec3 pivotAt{0.0f}; // the Pivot node's origin, for parts marked pivot
};

const std::map<std::string, Look, std::less<>>& looks() {
    static const std::map<std::string, Look, std::less<>> table = {
        {"spawner", {1.0f, {
            {Shape::Box, {1.0f, 1.0f, 1.0f}, {0.0f, 0.51294297f, 0.0f}, 0, 0, {1, 1, 1}, true},
            // CSGMesh3D2 (subtraction, black): the doorway on the front, as a dark panel.
            {Shape::Box, {0.78f, 0.795f, 0.02f}, {0.009042978f, 0.5053365f, 0.505f}, 0, 0, {0.02f, 0.02f, 0.02f}},
            {Shape::Hemisphere, {0.47f, 0.375f, 0.0f}, {0.0007337928f, 0.92139227f, -0.05856353f}, 0, 0, {1, 1, 1}, true},
        }}},
        {"generator", {1.5f, {
            // The source's blue is the team's colour (the user, 2026-12-30): the box and sphere take it; the
            // capsules stay the source's blue.
            {Shape::Box, {0.7f, 1.0f, 0.74f}, {0.0f, 0.50786847f, 0.0f}, 0, 0, {0.2f, 0.2f, 1.0f}, true},
            {Shape::Capsule, {0.1f, 0.5f, 0}, {0.35642928f, 0.7174356f, -0.13898581f}, 0, 0, {0.2f, 0.2f, 1.0f}},
            {Shape::Capsule, {0.1f, 0.5f, 0}, {0.35642928f, 0.7174356f, 0.003331244f}, 0, 0, {0.2f, 0.2f, 1.0f}},
            {Shape::Capsule, {0.1f, 0.5f, 0}, {0.35642928f, 0.7174356f, 0.13160259f}, 0, 0, {0.2f, 0.2f, 1.0f}},
            {Shape::Sphere, {0.3f, 0.4f, 0}, {0.0f, 0.94325066f, 0.0f}, 0, 0, {0.2f, 0.2f, 1.0f}, true},
            {Shape::Capsule, {0.1f, 0.5f, 0}, {-0.18632889f, 0.3068549f, -0.37844324f}, 90, 0, {0.2f, 0.2f, 1.0f}},
            {Shape::Capsule, {0.1f, 0.5f, 0}, {-0.044299096f, 0.3068549f, -0.36940545f}, 90, 0, {0.2f, 0.2f, 1.0f}},
            {Shape::Capsule, {0.1f, 0.5f, 0}, {0.08371334f, 0.3068549f, -0.36125958f}, 90, 0, {0.2f, 0.2f, 1.0f}},
        }}},
        {"turret", {2.0f, {
            {Shape::Box, {1.0f, 0.5f, 1.0f}, {0.0f, 0.27302725f, 0.0014460683f}, 0, 0, {0.60784316f, 0.60784316f, 0.37254903f}},
            {Shape::Cylinder, {0.4f, 0.5f, 0.2f}, {-0.0032975674f, 0.61974f, 0.0057737827f}, 0, 0, {0.3779188f, 0.37791887f, 0.37791884f}},
            {Shape::Capsule, {0.1f, 1.2f, 0}, {-0.18755639f, 0.8297442f, -0.26718447f}, 0, 100, {1, 1, 1}, true},
            {Shape::Capsule, {0.1f, 1.2f, 0}, {0.17838365f, 0.8297442f, -0.26718447f}, 0, 100, {1, 1, 1}, true},
        }}},
        // The player's turret (PlayerAgent.tscn's carried_building). BarrelMesh: a capsule turned onto
        // the Pivot's -Z, its centre 0.363 m out.
        {"small_turret", {1.0f, {
            {Shape::Box, {0.5f, 0.82f, 0.5f}, {0.0f, 0.43519545f, 0.0f}, 0, 0, {0.45f, 0.45f, 0.45f}},
            {Shape::Sphere, {0.2f, 0.4f, 0}, {0.0f, 1.1539515f, 0.0f}, 0, 0, {1, 1, 1}, true, 1.0f, true},
            {Shape::Capsule, {0.05f, 0.6f, 0}, {0.0f, 1.1539515f, -0.36346525f}, 0, 90, {0.3f, 0.3f, 0.3f}, false, 1.0f, true},
        }, {0.0f, 1.1539515f, 0.0f}}},
        // The gem extractor (docs/design/ECONOMY.md; not in the source): a team-coloured plinth, a drill
        // column and a cut gem on top. Placed by a gem deposit, it pays its team gems.
        {"gem_extractor", {1.0f, {
            {Shape::Box, {0.5f, 0.25f, 0.5f}, {0.0f, 0.125f, 0.0f}, 0, 0, {1, 1, 1}, true},
            {Shape::Cylinder, {0.06f, 0.08f, 0.25f}, {0.0f, 0.375f, 0.0f}, 0, 0, {0.4f, 0.4f, 0.42f}},
            {Shape::Crystal, {0.1f, 0.24f, 0}, {0.0f, 0.62f, 0.0f}, 0, 0, {0.35f, 0.85f, 1.0f}},
        }}},
        // The gem deposit (docs/design/ECONOMY.md; not in the source): a low rock and a cluster of cut
        // crystals, a placeholder until a real model. Endless; extractors placed by it bring in gems.
        {"gem_deposit", {1.0f, {
            {Shape::Rock, {0.24f, 0.12f, 0}, {0.0f, 0.0f, 0.0f}, 0, 0, {0.34f, 0.31f, 0.36f}},
            {Shape::Crystal, {0.09f, 0.5f, 0}, {0.0f, 0.27f, 0.0f}, 0, 0, {0.35f, 0.85f, 1.0f}},
            {Shape::Crystal, {0.06f, 0.32f, 0}, {0.1f, 0.17f, 0.06f}, 40, 25, {0.45f, 0.9f, 1.0f}},
            {Shape::Crystal, {0.055f, 0.28f, 0}, {-0.09f, 0.15f, -0.05f}, 200, 25, {0.3f, 0.75f, 0.95f}},
        }}},
        // The flag stand (flag_stand.tscn; a building since 2026-12-30, the user): its disc, r 0.3, 0.1 m
        // thick, its middle at the origin, in the team's colour. CTF's home for a flag (game_types/ctf.h).
        {"flag_stand", {1.0f, {
            {Shape::Cylinder, {0.3f, 0.3f, 0.1f}, {0.0f, 0.0f, 0.0f}, 0, 0, {1, 1, 1}, true},
        }}},
        {"inventory_station", {1.5f, {
            {Shape::Cylinder, {0.095f, 0.25f, 0.05f}, {0.0f, 0.056973577f, 0.0f}, 0, 0, {1, 1, 1}, true}, // its base: the team's
            // Glow: StandardMaterial3D transparency 1 (alpha), albedo alpha 0.3019608.
            {Shape::Cylinder, {0.25f, 0.25f, 1.0f}, {0.0f, 0.52533853f, 0.0f}, 0, 0, {0.38039216f, 1.0f, 1.0f}, false, 0.3019608f},
        }}},
    };
    return table;
}

MeshData meshOf(const Part& p) {
    switch (p.shape) {
    case Shape::Box: return prim::box(p.a);
    case Shape::Sphere: return prim::sphere(p.a.x, p.a.y);
    case Shape::Hemisphere: return prim::sphere(p.a.x, p.a.y, 16, 8, true);
    case Shape::Capsule: return prim::capsule(p.a.x, p.a.y);
    case Shape::Cylinder: return prim::cylinder(p.a.x, p.a.y, p.a.z);
    case Shape::Crystal: return prim::faceted(prim::sphere(p.a.x, p.a.y, 6, 2)); // a hexagonal bipyramid
    case Shape::Rock: return prim::faceted(prim::sphere(p.a.x, p.a.y, 7, 2, true));
    }
    return prim::box();
}

// Marks a part that takes the team's colour.
struct TeamPart {};

} // namespace

bool addBuildingParts(Scene& scene, EntityId building, std::string_view kind, const glm::vec3& teamColour) {
    const auto it = looks().find(kind);
    if (it == looks().end() || !scene.renderer) return false;
    static Renderer* uploadedFor = nullptr;
    static std::map<std::string, Draw3D> meshes; // one upload per kind and part
    if (uploadedFor != scene.renderer) meshes.clear(), uploadedFor = scene.renderer;
    Registry& reg = scene.registry;
    const Look& look = it->second;
    EntityId pivot = kNoEntity;
    for (std::size_t i = 0; i < look.parts.size(); ++i) {
        const Part& p = look.parts[i];
        if (p.pivot && pivot == kNoEntity) {
            pivot = reg.create();
            reg.add<Transform>(pivot, {.position = look.pivotAt * look.scale});
            reg.add<BuildingPivot>(pivot);
            attachChild(scene, building, pivot);
        }
        const std::string key = std::format("{}/{}", kind, i);
        auto m = meshes.find(key);
        if (m == meshes.end()) m = meshes.emplace(key, prim::draw3D(*scene.renderer, meshOf(p), p.colour)).first;
        Draw3D d = m->second;
        d.colour = p.team ? teamColour : p.colour;
        d.opacity = p.opacity;
        const EntityId e = reg.create();
        const glm::vec3 local = p.pivot ? p.at - look.pivotAt : p.at;
        reg.add<Transform>(e, {.position = local * look.scale, .yawDeg = p.yawDeg, .scale = glm::vec3(look.scale), .pitchDeg = p.pitchDeg});
        reg.add<Draw3D>(e, d);
        if (p.team) reg.add<TeamPart>(e);
        attachChild(scene, p.pivot ? pivot : building, e);
    }
    return true;
}

PrefabLook buildingPartsLook(std::string_view kind, const glm::vec3& teamColour) {
    const auto it = looks().find(kind);
    if (it == looks().end()) return {};
    static std::map<std::string, std::shared_ptr<const MeshData>> meshes; // kept alive: the engine uploads each once
    const Look& look = it->second;
    PrefabLook out;
    for (std::size_t i = 0; i < look.parts.size(); ++i) {
        const Part& p = look.parts[i];
        std::shared_ptr<const MeshData>& mesh = meshes[std::format("{}/{}", kind, i)];
        if (!mesh) mesh = std::make_shared<const MeshData>(meshOf(p));
        // A pivot's parts sit where the scene has them while it is unturned: at * scale either way.
        out.parts.push_back({.kind = PrefabLook::Kind::Mesh, .mesh = mesh, .size = glm::vec3(look.scale), .offset = p.at * look.scale,
                             .yawDeg = p.yawDeg, .pitchDeg = p.pitchDeg, .colour = p.team ? teamColour : p.colour});
    }
    return out;
}

EntityId buildingPivot(const Scene& scene, EntityId building) {
    for (const EntityId c : childrenOf(scene, building))
        if (scene.registry.has<BuildingPivot>(c)) return c;
    return kNoEntity;
}

void shadeBuildingParts(Scene& scene, EntityId building, float factor) {
    for (const EntityId c : childrenOf(scene, building)) {
        if (scene.registry.has<BuildingPivot>(c)) shadeBuildingParts(scene, c, factor);
        else if (Draw3D* d = scene.registry.get<Draw3D>(c)) d->colour *= factor;
    }
}

int tintBuildingParts(Scene& scene, EntityId building, const glm::vec3& teamColour) {
    int tinted = 0;
    for (const EntityId c : childrenOf(scene, building)) {
        if (scene.registry.has<BuildingPivot>(c)) tinted += tintBuildingParts(scene, c, teamColour); // its parts too
        else if (scene.registry.has<TeamPart>(c))
            if (Draw3D* d = scene.registry.get<Draw3D>(c)) d->colour = teamColour, ++tinted;
    }
    return tinted;
}

} // namespace squadfare
