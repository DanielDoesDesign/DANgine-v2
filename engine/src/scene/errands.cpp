#include <dangine/errands.h>

#include <dangine/components.h>
#include <dangine/dangine.h>
#include <dangine/player.h>
#include <dangine/quests.h>
#include <dangine/scene.h>

#include <cmath>
#include <format>

namespace dangine {

namespace {

constexpr float kTimeout = 240.0f; // give up after this long (game seconds)

bool startVisit(Scene& scene, Errand& e, std::string& error) {
    scene.registry.each<Npc>([&](EntityId n, Npc& npc) {
        if (npc.id == e.what) e.target = n;
    });
    if (!e.target) error = std::format("no '{}' here", e.what);
    return e.target != kNoEntity;
}

void updateVisit(Scene& scene, Errand& e, float) {
    const Transform* t = scene.registry.get<Transform>(e.target);
    if (!t) return stopErrand(scene, "gone");
    const glm::vec3 me = scene.player->body().position;
    if (flatDistance(me, t->position) > 2.0f) {
        if (e.repath <= 0.0f || !scene.player->goalActive()) {
            e.repath = 2.0f;
            // Stop short of the person (they are solid), on the side we come from.
            glm::vec3 to = me - t->position;
            to.y = 0.0f;
            const glm::vec3 goal = t->position + (glm::length(to) > 0.1f ? glm::normalize(to) : glm::vec3(0, 0, 1)) * 1.4f;
            errandWalkTo(scene, e, goal);
        }
        return;
    }
    scene.player->stop();
    scene.player->lookAt(t->position + glm::vec3(0.0f, 1.5f, 0.0f), 0.2f);
    const std::string said = scene.quests ? talkTo(scene, *scene.quests, e.target) : "idle";
    stopErrand(scene, said);
}

bool startEnter(Scene& scene, Errand& e, std::string& error) {
    scene.registry.each<Portal>([&](EntityId p, Portal& portal) {
        if (portal.level == e.what) e.target = p;
    });
    if (!e.target) error = std::format("no door to '{}' here", e.what);
    return e.target != kNoEntity;
}

// Going through the door changes the level, which errandSystem reports as done.
void updateEnter(Scene& scene, Errand& e, float) {
    const Portal* p = scene.registry.get<Portal>(e.target);
    if (!p) return stopErrand(scene, "gone");
    const glm::vec3 me = scene.player->body().position;
    const glm::vec3 door = (p->trigger.min + p->trigger.max) * 0.5f;
    if (const Sealed* s = scene.registry.get<Sealed>(e.target); s && !scene.flags.contains(s->flag) && flatDistance(me, door) < 2.5f) {
        return stopErrand(scene, "sealed");
    }
    if (e.repath <= 0.0f || !scene.player->goalActive()) {
        e.repath = 3.0f;
        errandWalkTo(scene, e, door);
    }
}

void addBuiltIns(Scene& scene) {
    if (scene.errandKinds.contains("visit")) return;
    scene.errandKinds["visit"] = {startVisit, updateVisit};
    scene.errandKinds["enter"] = {startEnter, updateEnter};
}

} // namespace

float flatDistance(const glm::vec3& a, const glm::vec3& b) { return std::hypot(a.x - b.x, a.z - b.z); }

void errandWalkTo(Scene& scene, Errand& errand, const glm::vec3& goal) {
    std::string error;
    if (!scene.player->goTo(goal, true, error)) errand.result = "no path: " + error;
}

void addErrandKind(Scene& scene, const std::string& name, ErrandKind kind) {
    addBuiltIns(scene);
    scene.errandKinds[name] = std::move(kind);
}

bool startErrand(Scene& scene, const std::string& kind, const std::string& what, std::string& error) {
    addBuiltIns(scene);
    const auto it = scene.errandKinds.find(kind);
    if (it == scene.errandKinds.end() || !scene.player) {
        error = "errand kinds:";
        for (const auto& [name, k] : scene.errandKinds) error += " " + name;
        return false;
    }
    Errand e;
    e.kind = kind;
    e.what = what;
    e.level = scene.world.name;
    if (!it->second.start(scene, e, error)) return false;
    e.active = true;
    scene.errand = e;
    return true;
}

void stopErrand(Scene& scene, const std::string& why) {
    if (!scene.errand.active) return;
    scene.errand.active = false;
    scene.errand.result = why;
    if (scene.player) {
        scene.player->stop();
        scene.player->stopTracking();
    }
    log::info("errand {} {}: {}", scene.errand.kind, scene.errand.what, why);
}

void errandSystem(Scene& scene, float dt) {
    Errand& e = scene.errand;
    if (!e.active) return;
    e.time += dt;
    e.repath -= dt;
    if (e.time > kTimeout) return stopErrand(scene, "timed out");
    if (scene.world.name != e.level) { // went through a door (enter) or the level changed under us
        return stopErrand(scene, e.kind == "enter" ? "done" : "level changed");
    }
    const auto it = scene.errandKinds.find(e.kind);
    if (it == scene.errandKinds.end() || !scene.player) return stopErrand(scene, "unknown kind");
    it->second.update(scene, e, dt);
}

} // namespace dangine
