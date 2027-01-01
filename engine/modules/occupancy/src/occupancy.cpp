#include <dangine/occupancy/occupancy.h>
#include <dangine/occupancy/probed_agent.h>

#include <dangine/agent.h>
#include <dangine/component_shapes.h>
#include <dangine/components.h>
#include <dangine/console.h>
#include <dangine/cvar.h>
#include <dangine/draw.h>
#include <dangine/devtools.h>
#include <dangine/scene_helpers.h>
#include <dangine/sleep.h>

#include <chrono>
#include <cstdlib>
#include <format>
#include <utility>

namespace dangine {

namespace {
CVar* gDraw = nullptr;

// The cell an occupant really holds (its record may be stale after a level reset).
bool holds(const Occupancy& occ, EntityId e, const Occupant& o) {
    return o.placed && occ.grid.occupant(o.cell) == e;
}

// Frees cells whose holder is gone or no longer an occupant of them (destroyed entities).
void sweep(Scene& scene, Occupancy& occ) {
    auto& reg = scene.registry;
    std::vector<std::pair<glm::ivec2, EntityId>> stale;
    occ.grid.eachHeld([&](glm::ivec2 c, EntityId e) {
        const Occupant* o = reg.get<Occupant>(e);
        if (!o || !o->placed || o->cell != c) stale.emplace_back(c, e);
    });
    for (const auto& [c, e] : stale) occ.grid.release(c, e);
}

// Takes the cell under `pos`, else the nearest free one; the cell, or kNoCell when the grid is full.
glm::ivec2 claimNear(Occupancy& occ, EntityId e, const glm::vec3& pos) {
    const glm::ivec2 here = occ.grid.cellAt(pos);
    if (occ.grid.claim(here, e)) return here;
    const auto free = occ.grid.nearestFree(here);
    if (!free || !occ.grid.claim(*free, e)) return kNoCell;
    return *free;
}
} // namespace

void Occupancy::reset(glm::vec2 min, glm::vec2 max, float cellSize) {
    grid.reset(min, max, cellSize);
    ground.min = min;
    ground.max = max;
}

ProbedGround levelGround(const World& world) {
    ProbedGround g;
    if (world.terrain) {
        const Heightfield* hf = &*world.terrain;
        g.min = {hf->origin.x, hf->origin.z};
        g.max = g.min + glm::vec2(hf->width(), hf->depth());
        g.height = [hf](float x, float z) { return hf->heightAt(x, z); };
        return g;
    }
    const GridMap* map = &world.map;
    if (map->rows.empty()) return g; // no plan (a scene level): unbounded, flat
    glm::ivec2 lo, hi;
    map->tileBounds(lo, hi);
    g.min = glm::vec2(lo) * map->tileSize;
    g.max = glm::vec2(hi) * map->tileSize;
    g.height = [map](float x, float z) { return gridFloorHeight(*map, {x, 0.0f, z}); };
    g.blocked = [map](const glm::vec3&, const glm::vec3& to) {
        const glm::ivec2 t = gridTileAt(*map, to);
        return !map->isOpen(t.x, t.y);
    };
    return g;
}

void resetOccupancy(const Scene& scene, Occupancy& occ) {
    occ.ground = levelGround(scene.world);
    if (occ.boundsHook) occ.boundsHook(occ.ground.min, occ.ground.max);
    if (occ.heightHook) occ.ground.height = occ.heightHook;
    if (occ.blockedHook) occ.ground.blocked = occ.blockedHook;
    occ.grid.reset(occ.ground.min, occ.ground.max, occ.grid.cellSize());
}

void registerOccupancyShapes() {
    static bool done = false;
    if (done) return;
    done = true;
    registerComponentShape<ProbedBody>("ProbedBody", [](const ProbedBody& b, const Registry&, EntityId, ShapeList& out) {
        out.push_back(ComponentShape::cylinder(glm::vec3(0.0f), b.radius, b.height, {0.4f, 1.0f, 0.4f, 1.0f}));
    });
}

void registerOccupancy(Scene& scene, Occupancy& occ) {
    Occupancy* o = &occ;
    // Level loads: the old level's cells go with it; the new level's ground and grid.
    scene.levelHooks.clearing = [o, prev = std::move(scene.levelHooks.clearing)](Scene& s) {
        if (prev) prev(s);
        o->grid.clear();
    };
    scene.levelHooks.finish = [o, prev = std::move(scene.levelHooks.finish)](Scene& s, const nlohmann::json& level) {
        resetOccupancy(s, *o);
        if (prev) prev(s, level);
    };
    scene.sleepRules.sleeper = [prev = std::move(scene.sleepRules.sleeper)](const Registry& reg, EntityId e) {
        return reg.has<ProbedBody>(e) || (prev && prev(reg, e));
    };
    static bool boundsAdded = false; // the helpers' list is the process's: once, however many scenes
    if (!boundsAdded) {
        boundsAdded = true;
        addBoundsHook([](const Registry& reg, EntityId e, const Transform& shown, glm::vec3& mn, glm::vec3& mx) {
            const ProbedBody* b = reg.get<ProbedBody>(e);
            if (!b) return false;
            mn = shown.position - glm::vec3(b->radius, 0.0f, b->radius);
            mx = shown.position + glm::vec3(b->radius, b->height, b->radius);
            return true;
        });
    }
    registerOccupancyShapes();

    gDraw = cvars().add("occ_draw", "0", "1: outline the occupancy grid's held cells (dangine_occupancy)");
    console().addCommand("occ_at", "occ_at x z: who holds the occupancy cell at (x, z), and the nearest free cell",
                         [o](const Console::Args& a, std::string& out) {
                             if (a.size() < 3) { // a[0] is the command's name
                                 out += "usage: occ_at x z\n";
                                 return;
                             }
                             const glm::vec3 p(std::strtof(a[1].c_str(), nullptr), 0.0f, std::strtof(a[2].c_str(), nullptr));
                             const glm::ivec2 c = o->grid.cellAt(p);
                             const EntityId e = o->grid.occupant(c);
                             out += std::format("cell {} {}: {}", c.x, c.y,
                                                !o->grid.inside(c) ? std::string("outside the grid")
                                                : e == kNoEntity   ? std::string("free")
                                                                   : std::format("entity {}", e));
                             if (const auto f = o->grid.nearestFree(c)) {
                                 const glm::vec3 w = o->grid.centre(*f);
                                 out += std::format("; nearest free {} {} at ({:.2f}, {:.2f})", f->x, f->y, w.x, w.z);
                             }
                             out += "\n";
                         });
    Scene* s = &scene;
    watch("occ_count", [o] { return static_cast<double>(o->grid.count()); }, "occupancy cells held");
    watch("occ_cells", [o] { return static_cast<double>(o->grid.size().x) * o->grid.size().y; }, "cells in the occupancy grid");
    watch("occ_bodies", [s] { return static_cast<double>(s->registry.count<ProbedBody>()); }, "probed bodies");
    watch("occ_stepped", [o] { return static_cast<double>(o->stepped); }, "probed bodies moved last tick (awake)");
    watch("occ_moving", [o] { return static_cast<double>(o->moving); }, "probed bodies moving across the ground last tick");
    watch("occ_unplaced", [o] { return static_cast<double>(o->unplaced); }, "occupants holding no cell (the grid full, or none)");
    watch("occ_ms", [o] { return o->ms; }, "probedBodySystem's time last tick (ms)");
}

bool placeOccupant(Scene& scene, Occupancy& occ, EntityId e) {
    auto& reg = scene.registry;
    Transform* t = reg.get<Transform>(e);
    if (!t) return false;
    Occupant& o = reg.has<Occupant>(e) ? *reg.get<Occupant>(e) : reg.add<Occupant>(e);
    if (holds(occ, e, o)) occ.grid.release(o.cell, e);
    o.placed = false;
    const glm::ivec2 c = claimNear(occ, e, t->position);
    if (c == kNoCell) return false;
    o.cell = c;
    o.placed = true;
    if (c != occ.grid.cellAt(t->position)) {
        const glm::vec3 w = occ.grid.centre(c);
        t->position = {w.x, occ.ground.heightAt(w.x, w.z), w.z};
        if (PrevPose* pp = reg.get<PrevPose>(e)) pp->position = t->position; // no glide
    }
    return true;
}

void releaseOccupant(Scene& scene, Occupancy& occ, EntityId e) {
    if (Occupant* o = scene.registry.get<Occupant>(e)) {
        if (holds(occ, e, *o)) occ.grid.release(o->cell, e);
        o->placed = false;
        o->cell = kNoCell;
    }
}

void probedBodySystem(Scene& scene, Occupancy& occ, float dt) {
    const auto t0 = std::chrono::steady_clock::now();
    auto& reg = scene.registry;

    // Destroyed occupants leave their cells behind: sweep when the grid holds more than the live ones.
    std::size_t live = 0;
    int unplaced = 0;
    reg.each<Occupant>([&](EntityId e, Occupant& o) {
        if (holds(occ, e, o)) ++live;
        else ++unplaced;
    });
    if (live < occ.grid.count()) sweep(scene, occ);

    int stepped = 0, moving = 0;
    reg.each<ProbedBody, Transform>([&](EntityId e, ProbedBody& body, Transform& t) {
        if (reg.has<Asleep>(e)) return;
        ++stepped;
        if (PrevPose* pp = reg.get<PrevPose>(e)) pp->position = t.position, pp->yawDeg = t.yawDeg;
        Occupant* o = reg.get<Occupant>(e);
        if (o && !holds(occ, e, *o)) { // first tick, or the grid was reset: take a cell
            o->placed = false;
            const glm::ivec2 c = claimNear(occ, e, t.position);
            if (c != kNoCell) {
                o->cell = c, o->placed = true, --unplaced;
                if (c != occ.grid.cellAt(t.position)) { // moved over to it (Squadfare lerps; a snap here)
                    const glm::vec3 w = occ.grid.centre(c);
                    t.position = {w.x, occ.ground.heightAt(w.x, w.z), w.z};
                    return;
                }
            }
        }
        const bool knocked = body.knockedBack();
        if (knocked) knockbackStep(body, dt); // knockback owns the velocity while it lasts
        else if (const Intent* in = reg.get<Intent>(e)) { // an agent's body: the intent sets the velocity
            const glm::vec3 v = intentVelocity(*in, body);
            body.velocity.x = v.x;
            body.velocity.z = v.z;
        }
        const bool holding = o && o->placed;
        if (holding) { // the hard block: no stepping into a cell another holds
            const glm::vec3 next = t.position + glm::vec3(body.velocity.x, 0.0f, body.velocity.z) * dt;
            const glm::ivec2 c = occ.grid.cellAt(next);
            if (c != o->cell && occ.grid.occupant(c) != kNoEntity) body.velocity.x = body.velocity.z = 0.0f;
        }
        const glm::vec3 before = t.position;
        t.position = probedMove(body, t.position, occ.ground, dt);
        moving += body.velocity.x != 0.0f || body.velocity.z != 0.0f;
        if (BodyState* st = reg.get<BodyState>(e)) *st = {body.velocity, body.grounded, knocked};
        if (!holding) return;
        const glm::ivec2 c = occ.grid.clampCell(occ.grid.cellAt(t.position));
        if (c == o->cell) return;
        if (occ.grid.claim(c, e)) {
            occ.grid.release(o->cell, e);
            o->cell = c;
        } else { // taken after all (a diagonal past the predicted cell): stay put
            t.position = before;
            body.velocity.x = body.velocity.z = 0.0f;
            --moving;
        }
    });
    occ.stepped = stepped;
    occ.moving = moving;
    occ.unplaced = unplaced;
    occ.ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
}

void drawOccupancy(const Occupancy& occ) {
    if (!gDraw || !gDraw->asBool()) return;
    const float h = occ.grid.cellSize() * 0.5f - 0.03f;
    const glm::vec4 colour{0.3f, 0.9f, 1.0f, 1.0f};
    occ.grid.eachHeld([&](glm::ivec2 c, EntityId) {
        glm::vec3 m = occ.grid.centre(c);
        m.y = occ.ground.heightAt(m.x, m.z) + 0.03f;
        draw::rect(m, {h, h}, {colour});
    });
}

} // namespace dangine
