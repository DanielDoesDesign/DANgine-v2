// The Mockup tab's view (mockup.h): its bench (bench.h) with the design's parts as entities, picked and
// dragged, the picked part's outline and the references row as overlays.
#include "mockup_state.h"

#include <dangine/camera/view_ray.h>
#include <dangine/editor/mockup.h>
#include <dangine/look_references.h>
#include <dangine/math.h>
#include <dangine/primitives.h>
#include <dangine/scene.h>

#include <imgui.h>

#include <algorithm>
#include <set>

namespace dangine {

namespace {

using namespace mockup;

// The part under the ray, nearest first; -1: none.
int pick(const ViewRay& ray) {
    const State& s = st();
    int best = -1;
    float bestT = 3.0e38f;
    for (int i = 0; i < static_cast<int>(s.doc.parts.size()); ++i) {
        const design::Part& p = s.doc.parts[static_cast<std::size_t>(i)];
        PartBox b;
        if (p.hidden || !partBox(p, b)) continue;
        const glm::mat4 inv = glm::inverse(b.matrix); // the ray in the part's own space: t is the same
        const glm::vec3 o = glm::vec3(inv * glm::vec4(ray.origin, 1.0f)), dir = glm::vec3(inv * glm::vec4(ray.dir, 0.0f));
        float t0 = 0.0f, t1 = 0.0f;
        if (math::clipRayToBox(o, dir, b.lo, b.hi, t0, t1) && t0 < bestT) bestT = t0, best = i;
    }
    return best;
}

// The references row starts at the design's right edge.
float designRight() {
    float right = 0.0f;
    for (const design::Part& p : st().doc.parts) {
        PartBox b;
        if (p.hidden || !partBox(p, b)) continue;
        for (int c = 0; c < 8; ++c) {
            const glm::vec3 q((c & 1) ? b.hi.x : b.lo.x, (c & 2) ? b.hi.y : b.lo.y, (c & 4) ? b.hi.z : b.lo.z);
            right = std::max(right, (b.matrix * glm::vec4(q, 1.0f)).x);
        }
    }
    return right;
}

// The bench's hooks, set once.
void hookBench() {
    static bool done = false;
    if (done) return;
    done = true;
    Bench& b = st().bench;
    b.hooks.beforeDraw = [](Renderer&, Scene& own, Scene*, const Camera& cam) {
        syncParts(own);
        // The game's systems over what it spawned (agents turn to this camera).
        if (const LookTick& tick = lookReferenceTick()) tick(own, ImGui::GetIO().DeltaTime, cam);
    };
    b.hooks.drawOver = [](Renderer& r, Scene& own, Scene* game, const Camera&) {
        State& s = st();
        if (!game) syncSpawned(own, {}, {}); // no game: nothing of it to show
        else mockupReferencesRender(r, *game, own, designRight());
        PartBox picked;
        if (const design::Part* p = selectedPart(); p && !p->hidden && s.outline && partBox(*p, picked))
            s.bench.drawBox(r, picked.matrix, picked.lo, picked.hi, {1.0f, 0.85f, 0.2f, 1.0f});
    };
    b.hooks.pick = pick;
    b.hooks.movable = [](int i) -> glm::vec3* {
        State& s = st();
        return i >= 0 && i < static_cast<int>(s.doc.parts.size()) ? &s.doc.parts[static_cast<std::size_t>(i)].position : nullptr;
    };
    b.hooks.picked = [](int i) { st().selected = i; };
    b.hooks.changed = [] { changed(); };
    b.hooks.toolbar = [] {
        ImGui::SameLine();
        ImGui::Checkbox("Outline", &st().outline);
        ImGui::SetItemTooltip("The yellow box round the picked part");
    };
    b.hooks.keys = [] {
        State& s = st();
        if (ImGui::IsKeyPressed(ImGuiKey_Delete)) removeSelected();
        if (ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_D)) duplicateSelected();
        if (ImGui::IsKeyPressed(ImGuiKey_F) && selectedPart()) s.bench.view.target = selectedPart()->position; // frame the pick
    };
}

} // namespace

void mockupRender(Renderer& r, Scene* scene) {
    State& s = st();
    hookBench();
    if (s.meshesFor != &r) s.meshes.clear(), s.meshesFor = &r; // a new renderer: the old handles mean nothing to it
    s.bench.gridCells = s.doc.gridCells;
    // One mesh per distinct shape, made when first needed and freed when no part uses it.
    std::set<std::string> used;
    for (const design::Part& p : s.doc.parts) {
        if (p.shape == design::Shape::Model) continue; // its file (mockup_scene.cpp)
        std::string key = meshKey(p);
        if (!s.meshes.contains(key)) s.meshes.emplace(key, prim::draw3D(r, design::partMesh(p)));
        used.insert(std::move(key));
    }
    for (auto it = s.meshes.begin(); it != s.meshes.end();) {
        if (used.contains(it->first)) {
            ++it;
            continue;
        }
        r.destroyMesh(it->second.mesh);
        if (it->second.litMesh) r.destroyMesh(it->second.litMesh);
        it = s.meshes.erase(it);
    }
    s.bench.render(r, scene);
}

void mockupViewPanel(Renderer* r) {
    hookBench();
    st().bench.viewPanel(r, "##mockup");
}

std::string mockupHint() { return "Mockup: " + Bench::hint() + "; F frames the pick, Del deletes, Ctrl+D duplicates"; }

} // namespace dangine
