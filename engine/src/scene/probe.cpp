#include <dangine/probe.h>
#include <dangine/scene_node.h>
#include <dangine/components.h>
#include <dangine/profiler.h>

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace dangine {

using nlohmann::json;

namespace {

json vec(const glm::vec3& v) {
    const auto r = [](float x) { return std::round(x * 100.0f) / 100.0f; };
    return json::array({r(v.x), r(v.y), r(v.z)});
}

void grow(AABB& box, bool& any, const glm::vec3& lo, const glm::vec3& hi) {
    box.min = any ? glm::min(box.min, lo) : lo;
    box.max = any ? glm::max(box.max, hi) : hi;
    any = true;
}

float rayBoxImpl(const glm::vec3& o, const glm::vec3& d, const AABB& b) {
    float t0 = 0.0f, t1 = std::numeric_limits<float>::max();
    for (int i = 0; i < 3; ++i) {
        if (std::abs(d[i]) < 1e-8f) {
            if (o[i] < b.min[i] || o[i] > b.max[i]) return -1.0f;
            continue;
        }
        float a = (b.min[i] - o[i]) / d[i], c = (b.max[i] - o[i]) / d[i];
        if (a > c) std::swap(a, c);
        t0 = std::max(t0, a);
        t1 = std::min(t1, c);
        if (t0 > t1) return -1.0f;
    }
    return t0;
}

} // namespace

float rayBox(const glm::vec3& o, const glm::vec3& d, const AABB& b) { return rayBoxImpl(o, d, b); }

namespace {
// A local box's eight corners through `xf`, into `out`.
void growCorners(AABB& out, bool& any, const glm::mat4& xf, const glm::vec3& lo, const glm::vec3& hi) {
    for (int i = 0; i < 8; ++i) {
        const glm::vec3 corner((i & 1) ? hi.x : lo.x, (i & 2) ? hi.y : lo.y, (i & 4) ? hi.z : lo.z);
        const glm::vec3 w = glm::vec3(xf * glm::vec4(corner, 1.0f));
        grow(out, any, w, w);
    }
}
} // namespace

bool entityBounds(Scene& scene, EntityId e, AABB& out) {
    const Registry& reg = scene.registry;
    const Transform* t = reg.get<Transform>(e);
    if (!t) return false;
    const glm::mat4 xf = worldTransform(scene, e);
    bool any = false;
    if (const PickBox* p = reg.get<PickBox>(e)) { // its own hitbox, chosen over what it draws
        growCorners(out, any, xf, p->min, p->max);
        return true;
    }
    if (const Solid* s = reg.get<Solid>(e)) grow(out, any, s->box.min, s->box.max); // a solid's box is in the world already
    if (const ModelVisual* m = reg.get<ModelVisual>(e); m && m->model) // lifted off the ground as it is drawn
        growCorners(out, any, glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, m->lift, 0.0f)) * xf, m->model->obj.boundsMin, m->model->obj.boundsMax);
    if (const Draw3D* d = reg.get<Draw3D>(e)) growCorners(out, any, xf, d->boundsMin, d->boundsMax);
    const glm::vec3 at(xf[3]);
    if (const SpriteVisual* sp = reg.get<SpriteVisual>(e)) {
        const glm::vec2 size = sp->size * glm::vec2(t->scale.x, t->scale.y);
        const glm::vec3 base = at + glm::vec3(0.0f, sp->lift, 0.0f);
        const float r = size.x * 0.5f; // a billboard turns to face you: treat it as a column
        grow(out, any, base - glm::vec3(r, 0.0f, r), base + glm::vec3(r, size.y, r));
    }
    if (const LightSource* l = reg.get<LightSource>(e)) { // its editor mark: a cross at its height, a line down
        constexpr float kHalf = 0.15f;
        grow(out, any, at - glm::vec3(kHalf, 0.0f, kHalf), at + glm::vec3(kHalf, l->height + kHalf, kHalf));
    }
    return any;
}

bool entityTreeBounds(Scene& scene, EntityId e, AABB& out) {
    bool any = false;
    std::vector<EntityId> todo{e};
    while (!todo.empty()) {
        const EntityId n = todo.back();
        todo.pop_back();
        AABB b;
        if (entityBounds(scene, n, b)) grow(out, any, b.min, b.max);
        for (const EntityId c : childrenOf(scene, n)) todo.push_back(c);
    }
    return any;
}

bool pickBox(Scene& scene, EntityId e, AABB& out) {
    if (scene.registry.has<ToolOnly>(e) || parentOf(scene, e) != kNoEntity) return false; // roots: a child counts with its root
    if (entityTreeBounds(scene, e, out)) return true;
    if (!scene.registry.has<LevelRef>(e)) return false;
    // A placed thing that shows nothing (a player start, a spawn point): a half-metre marker.
    const glm::vec3 at = worldPosition(scene, e);
    out = {at - glm::vec3(0.25f, 0.0f, 0.25f), at + glm::vec3(0.25f, 0.5f, 0.25f)};
    return true;
}

EntityId pickEntity(Scene& scene, const glm::vec3& origin, const glm::vec3& dir, float maxDistance, float* distance, EntityId ignore) {
    DANGINE_ZONE("raycast");
    DANGINE_ZONE("entity ray"); // which ray, under the "raycast" all ray queries share
    EntityId best = kNoEntity;
    float bestT = maxDistance;
    scene.registry.each<Transform>([&](EntityId e, Transform&) {
        AABB box;
        if (e == ignore || !pickBox(scene, e, box)) return;
        const float t = rayBoxImpl(origin, dir, box);
        if (t >= 0.0f && t < bestT) bestT = t, best = e;
    });
    if (distance) *distance = bestT;
    return best;
}

json probeRay(Scene& scene, const glm::vec3& origin, const glm::vec3& dir, float maxDistance, EntityId ignore) {
    DANGINE_ZONE("raycast");
    DANGINE_ZONE("probe ray"); // which ray, under the "raycast" all ray queries share
    // Nearest entity.
    float bestT = maxDistance;
    EntityId best = kNoEntity;
    AABB bestBox;
    scene.registry.each<Transform>([&](EntityId e, Transform&) {
        if (e == ignore || e == scene.playerEntity) return;
        AABB box;
        if (!entityBounds(scene, e, box)) return;
        const float t = rayBoxImpl(origin, dir, box);
        if (t >= 0.0f && t < bestT) bestT = t, best = e, bestBox = box;
    });

    const GridMap& map = scene.world.map;
    if (!scene.world.terrain && map.width() == 0) { // no grid (a tile or scene level): its collision says what the ray meets
        RayHit level;
        if (scene.world.collision.raycast(origin, dir, bestT, level))
            return {{"hit", "level"}, {"distance", std::round(level.distance * 100.0f) / 100.0f}, {"point", vec(level.point)}};
    } else {
    // World geometry: march in small steps (walls, floor, ceiling, terrain) up to the entity hit.
    const float step = 0.02f;
    glm::ivec2 prevTile = gridTileAt(map, origin);
    for (float t = 0.0f; t < bestT; t += step) {
        const glm::vec3 p = origin + dir * t;
        json hit;
        if (scene.world.terrain) {
            if (p.y <= scene.world.terrain->heightAt(p.x, p.z)) {
                hit = {{"hit", "terrain"}};
                const int b = scene.world.biomes.at({p.x, p.z});
                if (b >= 0) hit["biome"] = scene.world.biomes.biomes[static_cast<std::size_t>(b)].name;
            }
        } else {
            const glm::ivec2 tile = gridTileAt(map, p);
            if (!map.isOpen(tile.x, tile.y)) {
                const char* side = tile.x > prevTile.x ? "west" : tile.x < prevTile.x ? "east" : tile.y > prevTile.y ? "north" : "south";
                hit = {{"hit", "wall"}, {"tile", {tile.x, tile.y}}, {"side", side}, {"texture", scene.world.surfaces.wall(prevTile)}};
            } else if (p.y <= 0.0f) {
                hit = {{"hit", "floor"}, {"tile", {tile.x, tile.y}}, {"texture", scene.world.surfaces.floor(tile)}};
            } else if (p.y >= map.wallHeight) {
                hit = {{"hit", "ceiling"}, {"tile", {tile.x, tile.y}}, {"texture", scene.world.surfaces.ceiling(tile)}};
            }
            prevTile = tile;
        }
        if (!hit.is_null()) {
            hit["distance"] = std::round(t * 100.0f) / 100.0f;
            hit["point"] = vec(p);
            return hit;
        }
    }
    }
    if (!best) return {{"hit", "nothing"}};
    const Name* n = scene.registry.get<Name>(best);
    json hit = {{"hit", "entity"}, {"kind", n ? n->kind : "?"}, {"id", best},
                {"distance", std::round(bestT * 100.0f) / 100.0f}, {"point", vec(origin + dir * bestT)},
                {"bounds", {vec(bestBox.min), vec(bestBox.max)}}};
    return hit;
}

} // namespace dangine
