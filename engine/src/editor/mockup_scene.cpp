// The Mockup's entities in its bench's scene (mockup_state.h, bench.h): the design's parts and the
// game's spawned references, drawn by renderSystem the way the game draws its own scene. No level, no
// player: the world's defaults light it evenly (ambient 1, no sun).
#include "mockup_state.h"

#include <dangine/assets.h>
#include <dangine/components.h>

#include <glm/gtc/matrix_transform.hpp>

namespace dangine::mockup {

namespace {

// A model part's file, loaded once in the scene's assets; nullptr when it does not load.
const ModelAsset* modelOf(const design::Part& p) {
    State& s = st();
    if (p.shape != design::Shape::Model || p.model.empty() || !s.entitiesIn || !s.entitiesIn->renderer) return nullptr;
    return s.entitiesIn->assets.model(*s.entitiesIn->renderer, p.model);
}

// A model stands on y 0 (its lowest point, scaled), as a game's look with `ground` does.
float modelLift(const design::Part& p, const ModelAsset& m) { return -m.obj.boundsMin.y * p.scale.y; }

} // namespace

bool partBox(const design::Part& p, PartBox& out) {
    if (p.shape == design::Shape::Model) {
        const ModelAsset* m = modelOf(p);
        if (!m) return false;
        out.matrix = glm::translate(glm::mat4(1.0f), {0.0f, modelLift(p, *m), 0.0f}) * design::partMatrix(p);
        out.lo = m->obj.boundsMin, out.hi = m->obj.boundsMax;
        return true;
    }
    const auto it = st().meshes.find(meshKey(p));
    if (it == st().meshes.end()) return false;
    out.matrix = design::partMatrix(p);
    out.lo = it->second.boundsMin, out.hi = it->second.boundsMax;
    return true;
}

// The bench made a new scene (a new renderer): the entities of the old one are gone with it.
void adopt(Scene& own) {
    State& s = st();
    if (s.entitiesIn == &own) return;
    s.entitiesIn = &own;
    s.partEntities.clear(), s.spawned.clear();
}

void syncParts(Scene& own) {
    State& s = st();
    adopt(own);
    Registry& reg = own.registry;
    const std::size_t n = s.doc.parts.size();
    while (s.partEntities.size() > n) reg.destroy(s.partEntities.back()), s.partEntities.pop_back();
    while (s.partEntities.size() < n) {
        const EntityId e = reg.create();
        reg.add<Transform>(e, {});
        s.partEntities.push_back(e);
    }
    for (std::size_t i = 0; i < n; ++i) {
        const design::Part& p = s.doc.parts[i];
        const EntityId e = s.partEntities[i];
        Transform& t = *reg.get<Transform>(e);
        t.position = p.position, t.yawDeg = p.yawDeg, t.pitchDeg = p.pitchDeg, t.rollDeg = p.rollDeg, t.scale = p.scale;
        if (p.shape == design::Shape::Model) { // the file, drawn as the game draws a model
            if (reg.has<Draw3D>(e)) reg.remove<Draw3D>(e);
            ModelVisual* mv = reg.get<ModelVisual>(e);
            if (!mv) mv = &reg.add<ModelVisual>(e, {});
            mv->model = modelOf(p);
            mv->lift = mv->model ? modelLift(p, *mv->model) : 0.0f;
            mv->tint = p.colour;
        } else {
            if (reg.has<ModelVisual>(e)) reg.remove<ModelVisual>(e);
            Draw3D* d = reg.get<Draw3D>(e);
            if (!d) d = &reg.add<Draw3D>(e, {});
            const auto mesh = s.meshes.find(meshKey(p));
            *d = mesh == s.meshes.end() ? Draw3D{} : mesh->second;
            d->colour = p.colour, d->opacity = p.opacity;
        }
        if (p.hidden != reg.has<Hidden>(e)) {
            if (p.hidden) reg.add<Hidden>(e, {});
            else reg.remove<Hidden>(e);
        }
    }
}

void syncSpawned(Scene& own, const std::vector<std::string>& want, const std::function<EntityId(std::size_t)>& spawn) {
    State& s = st();
    adopt(own);
    Registry& reg = own.registry;
    const auto drop = [&](State::Spawned& had) {
        if (had.entity != kNoEntity && reg.alive(had.entity)) reg.destroy(had.entity);
        had = {};
    };
    for (std::size_t i = want.size(); i < s.spawned.size(); ++i) drop(s.spawned[i]);
    s.spawned.resize(want.size());
    for (std::size_t i = 0; i < want.size(); ++i) {
        State::Spawned& had = s.spawned[i];
        if (had.key == want[i]) continue;
        drop(had);
        had.key = want[i];
        if (!want[i].empty()) had.entity = spawn(i);
    }
}

} // namespace dangine::mockup
