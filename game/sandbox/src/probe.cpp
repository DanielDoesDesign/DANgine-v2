#include "probe.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <limits>

using dangine::AABB;
using dangine::Entity;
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

// Slab test: entry distance of the ray into the box, or a negative number for a miss.
float rayBox(const glm::vec3& o, const glm::vec3& d, const AABB& b) {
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

bool entityBounds(GameContext& ctx, Entity e, AABB& out) {
    const dangine::Transform* t = ctx.scene.registry.get<dangine::Transform>(e);
    if (!t) return false;
    bool any = false;
    if (const dangine::Solid* s = ctx.scene.registry.get<dangine::Solid>(e)) grow(out, any, s->box.min, s->box.max);
    if (const dangine::ModelVisual* m = ctx.scene.registry.get<dangine::ModelVisual>(e); m && m->model) {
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
    if (const dangine::SpriteVisual* sp = ctx.scene.registry.get<dangine::SpriteVisual>(e)) {
        const glm::vec2 size = sp->size * glm::vec2(t->scale.x, t->scale.y);
        const glm::vec3 base = t->position + glm::vec3(0.0f, sp->lift, 0.0f);
        const float r = size.x * 0.5f; // a billboard turns to face you: treat it as a column
        grow(out, any, base - glm::vec3(r, 0.0f, r), base + glm::vec3(r, size.y, r));
    }
    return any;
}

json probeRay(GameContext& ctx, const glm::vec3& origin, const glm::vec3& dir, float maxDistance, Entity ignore) {
    // Nearest entity.
    float bestT = maxDistance;
    Entity best = dangine::kNoEntity;
    AABB bestBox;
    ctx.scene.registry.each<dangine::Transform>([&](Entity e, dangine::Transform&) {
        if (e == ignore || e == ctx.scene.playerEntity) return;
        AABB box;
        if (!entityBounds(ctx, e, box)) return;
        const float t = rayBox(origin, dir, box);
        if (t >= 0.0f && t < bestT) bestT = t, best = e, bestBox = box;
    });

    // World geometry: march in small steps (walls, floor, ceiling, terrain) up to the entity hit.
    const dangine::GridMap& map = ctx.scene.world.map;
    const float step = 0.02f;
    glm::ivec2 prevTile = dangine::gridTileAt(map, origin);
    for (float t = 0.0f; t < bestT; t += step) {
        const glm::vec3 p = origin + dir * t;
        json hit;
        if (ctx.scene.world.terrain) {
            if (p.y <= ctx.scene.world.terrain->heightAt(p.x, p.z)) {
                hit = {{"hit", "terrain"}};
                const int b = ctx.scene.world.biomes.at({p.x, p.z});
                if (b >= 0) hit["biome"] = ctx.scene.world.biomes.biomes[static_cast<std::size_t>(b)].name;
            }
        } else {
            const glm::ivec2 tile = dangine::gridTileAt(map, p);
            if (!map.isOpen(tile.x, tile.y)) {
                const char* side = tile.x > prevTile.x ? "west" : tile.x < prevTile.x ? "east" : tile.y > prevTile.y ? "north" : "south";
                hit = {{"hit", "wall"}, {"tile", {tile.x, tile.y}}, {"side", side}, {"texture", ctx.scene.world.surfaces.wall(prevTile)}};
            } else if (p.y <= 0.0f) {
                hit = {{"hit", "floor"}, {"tile", {tile.x, tile.y}}, {"texture", ctx.scene.world.surfaces.floor(tile)}};
            } else if (p.y >= map.wallHeight) {
                hit = {{"hit", "ceiling"}, {"tile", {tile.x, tile.y}}, {"texture", ctx.scene.world.surfaces.ceiling(tile)}};
            }
            prevTile = tile;
        }
        if (!hit.is_null()) {
            hit["distance"] = std::round(t * 100.0f) / 100.0f;
            hit["point"] = vec(p);
            return hit;
        }
    }
    if (!best) return {{"hit", "nothing"}};
    const dangine::Name* n = ctx.scene.registry.get<dangine::Name>(best);
    json hit = {{"hit", "entity"}, {"kind", n ? n->kind : "?"}, {"id", best},
                {"distance", std::round(bestT * 100.0f) / 100.0f}, {"point", vec(origin + dir * bestT)},
                {"bounds", {vec(bestBox.min), vec(bestBox.max)}}};
    if (const Exhibit* x = ctx.scene.registry.get<Exhibit>(best)) hit["exhibit"] = x->label;
    return hit;
}
