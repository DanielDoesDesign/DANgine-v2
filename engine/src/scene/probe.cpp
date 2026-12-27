#include <dangine/probe.h>
#include <dangine/scene_node.h>
#include <dangine/components.h>

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <limits>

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

bool entityBounds(Scene& scene, EntityId e, AABB& out) {
    const Transform* t = scene.registry.get<Transform>(e);
    if (!t) return false;
    bool any = false;
    if (const Solid* s = scene.registry.get<Solid>(e)) grow(out, any, s->box.min, s->box.max);
    if (const ModelVisual* m = scene.registry.get<ModelVisual>(e); m && m->model) {
        const glm::mat4 xf = glm::scale(glm::rotate(glm::translate(glm::mat4(1.0f), t->position), glm::radians(t->yawDeg),
                                                    glm::vec3(0, 1, 0)),
                                        t->scale);
        const glm::vec3 lo = m->model->obj.boundsMin, hi = m->model->obj.boundsMax;
        for (int i = 0; i < 8; ++i) {
            const glm::vec3 corner((i & 1) ? hi.x : lo.x, (i & 2) ? hi.y : lo.y, (i & 4) ? hi.z : lo.z);
            const glm::vec3 w = glm::vec3(xf * glm::vec4(corner, 1.0f));
            grow(out, any, w, w);
        }
    }
    if (const Draw3D* d = scene.registry.get<Draw3D>(e)) { // a primitive: its bounds where the node is
        const glm::mat4 xf = worldTransform(scene, e);
        for (int i = 0; i < 8; ++i) {
            const glm::vec3 corner((i & 1) ? d->boundsMax.x : d->boundsMin.x, (i & 2) ? d->boundsMax.y : d->boundsMin.y,
                                   (i & 4) ? d->boundsMax.z : d->boundsMin.z);
            const glm::vec3 w = glm::vec3(xf * glm::vec4(corner, 1.0f));
            grow(out, any, w, w);
        }
    }
    if (const SpriteVisual* sp = scene.registry.get<SpriteVisual>(e)) {
        const glm::vec2 size = sp->size * glm::vec2(t->scale.x, t->scale.y);
        const glm::vec3 base = t->position + glm::vec3(0.0f, sp->lift, 0.0f);
        const float r = size.x * 0.5f; // a billboard turns to face you: treat it as a column
        grow(out, any, base - glm::vec3(r, 0.0f, r), base + glm::vec3(r, size.y, r));
    }
    return any;
}

json probeRay(Scene& scene, const glm::vec3& origin, const glm::vec3& dir, float maxDistance, EntityId ignore) {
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
