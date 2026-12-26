#include <dangine/cutscene.h>

#include <dangine/dialogue.h>
#include <dangine/components.h>
#include <dangine/rigs.h>

#include <dangine/files.h>
#include <dangine/log.h>
#include <dangine/sequence.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>

namespace dangine {

using json = nlohmann::json;

namespace {

struct Playing { // the cutscene playing
    std::string name;
    Sequence seq;
    Camera camera;
    std::map<std::string, EntityId> actors; // spawned by the scene (removed when it ends)
    float fade = 0.0f;                    // 1 = black
    bool letterbox = true;
    std::string title, sub;
    float titleLeft = 0.0f, titleTime = 0.0f;
    bool active = false;
};

Playing g;

glm::vec3 vec3Of(const json& j, glm::vec3 fallback = glm::vec3(0.0f)) {
    if (!j.is_array() || j.size() < 3) return fallback;
    return {j[0].get<float>(), j[1].get<float>(), j[2].get<float>()};
}

Ease easeOf(const json& j, Ease fallback) {
    Ease e = fallback;
    if (j.contains("ease")) easeFromName(j["ease"].get<std::string>(), e);
    return e;
}

float groundAt(Scene& scene, float x, float z) {
    RayHit hit;
    if (scene.world.collision.raycast({x, 80.0f, z}, {0.0f, -1.0f, 0.0f}, 200.0f, hit)) return hit.point.y;
    if (scene.world.terrain) return scene.world.terrain->heightAt(x, z);
    return 0.0f;
}

EntityId who(Scene& scene, const std::string& id) {
    if (const auto it = g.actors.find(id); it != g.actors.end()) return it->second;
    return findSpeaker(scene, id);
}

// Camera angles that look from `pos` at `look`.
void aim(Camera& cam, const glm::vec3& pos, const glm::vec3& look) {
    cam.position = pos;
    const glm::vec3 d = look - pos;
    if (glm::length(d) < 1e-4f) return;
    const glm::vec3 f = glm::normalize(d);
    cam.yaw = std::atan2(-f.x, -f.z);
    cam.pitch = std::asin(std::clamp(f.y, -1.0f, 1.0f));
}

float wrapAngle(float a) { // to (-pi, pi]
    const float pi = 3.14159265f;
    while (a > pi) a -= 2.0f * pi;
    while (a <= -pi) a += 2.0f * pi;
    return a;
}

// One verb of a step as an action.
SeqAction verb(Scene& scene, const std::string& name, const json& v) {
    if (name == "wait") return waitAction(v.get<float>());
    if (name == "camera") {
        const glm::vec3 pos = vec3Of(v.value("pos", json()), g.camera.position);
        const glm::vec3 look = vec3Of(v.value("look", json()), pos + g.camera.forward());
        const float time = v.value("time", 0.0f);
        auto from = std::make_shared<Camera>();
        auto started = std::make_shared<bool>(false);
        Camera to;
        aim(to, pos, look);
        return tweenAction(time, easeOf(v, Ease::InOutQuad), [from, started, to](float k) {
            if (!*started) *from = g.camera, *started = true;
            g.camera.position = from->position + (to.position - from->position) * k;
            g.camera.yaw = from->yaw + wrapAngle(to.yaw - from->yaw) * k;
            g.camera.pitch = from->pitch + (to.pitch - from->pitch) * k;
        }, "camera");
    }
    if (name == "spawn") {
        return callAction([&scene, v] {
            const json at = v.value("at", json::array({0, 0}));
            const float x = at[0].get<float>(), z = at[1].get<float>();
            const float y = v.contains("y") ? v["y"].get<float>() : groundAt(scene, x, z);
            const EntityId e = scene.registry.create(); // an actor: a rig and its animator (setRig)
            scene.registry.add<Name>(e, {"rig"});
            scene.registry.add<Transform>(e, {{x, y, z}, v.value("yaw", 0.0f)});
            setRig(scene, e, v.value("model", std::string("assets/models/bb/actor.bbmodel")));
            if (v.contains("clip")) playClip(scene, e, v["clip"].get<std::string>(), {.loop = Loop::Loop});
            g.actors[v.value("id", std::string("actor"))] = e;
        }, "spawn");
    }
    if (name == "move") {
        const std::string id = v.value("id", std::string());
        const json to = v.value("to", json::array({0, 0}));
        const glm::vec2 dest{to[0].get<float>(), to[1].get<float>()};
        const float time = std::max(0.01f, v.value("time", 1.0f));
        const std::string clip = v.value("clip", std::string("walk")), then = v.value("then", std::string("idle"));
        auto start = std::make_shared<glm::vec2>(0.0f);
        auto begun = std::make_shared<bool>(false);
        auto t = std::make_shared<float>(0.0f);
        const auto place = [&scene, id, dest, start, then](float k, bool end) {
            const EntityId e = who(scene, id);
            Transform* tr = e ? scene.registry.get<Transform>(e) : nullptr;
            if (!tr) return;
            const glm::vec2 p = *start + (dest - *start) * k;
            tr->position = {p.x, groundAt(scene, p.x, p.y), p.y};
            if (end && !then.empty()) playClip(scene, e, then, {.loop = Loop::Loop});
        };
        return {[&scene, id, dest, time, clip, start, begun, t, place](float dt) {
                    const EntityId e = who(scene, id);
                    Transform* tr = e ? scene.registry.get<Transform>(e) : nullptr;
                    if (!tr) return true;
                    if (!*begun) {
                        *begun = true;
                        *start = {tr->position.x, tr->position.z};
                        const glm::vec2 d = dest - *start;
                        if (glm::length(d) > 1e-3f) tr->yawDeg = glm::degrees(std::atan2(d.x, d.y));
                        playClip(scene, e, clip, {.loop = Loop::Loop});
                    }
                    *t += dt;
                    const float k = std::min(1.0f, *t / time);
                    place(k, k >= 1.0f);
                    return k >= 1.0f;
                },
                [&scene, id, start, begun, place] {
                    if (!*begun) {
                        const EntityId e = who(scene, id);
                        if (const Transform* tr = e ? scene.registry.get<Transform>(e) : nullptr) *start = {tr->position.x, tr->position.z};
                    }
                    place(1.0f, true);
                },
                "move " + id};
    }
    if (name == "turn") {
        const std::string id = v.value("id", std::string());
        const float yaw = v.value("yaw", 0.0f);
        auto from = std::make_shared<float>(0.0f);
        auto begun = std::make_shared<bool>(false);
        return tweenAction(v.value("time", 0.4f), Ease::InOutQuad, [&scene, id, yaw, from, begun](float k) {
            Transform* tr = scene.registry.get<Transform>(who(scene, id));
            if (!tr) return;
            if (!*begun) *from = tr->yawDeg, *begun = true;
            tr->yawDeg = *from + glm::degrees(wrapAngle(glm::radians(yaw - *from))) * k;
        }, "turn " + id);
    }
    if (name == "anim") {
        const std::string id = v.value("id", std::string()), clip = v.value("clip", std::string());
        const bool loop = v.value("loop", false), wait = v.value("wait", false);
        auto begun = std::make_shared<bool>(false);
        return {[&scene, id, clip, loop, wait, begun](float) {
                    const EntityId e = who(scene, id);
                    if (!*begun) {
                        *begun = true;
                        playClip(scene, e, clip, {.loop = loop ? Loop::Loop : Loop::Once});
                    }
                    return !wait || loop || clipFinished(scene, e);
                },
                [] {}, "anim " + id};
    }
    if (name == "say") {
        const std::string id = v.value("id", std::string());
        std::vector<std::string> lines;
        if (v["text"].is_array()) for (const json& l : v["text"]) lines.push_back(l.get<std::string>());
        else lines.push_back(v.value("text", std::string()));
        SayOptions opt;
        opt.name = v.value("name", std::string());
        auto begun = std::make_shared<bool>(false);
        return {[&scene, id, lines, opt, begun](float) {
                    const EntityId e = who(scene, id);
                    if (!e) return true;
                    if (!*begun) {
                        *begun = true;
                        say(scene, e, lines, opt);
                        if (g.actors.count(id)) playClip(scene, e, "talk", {.loop = Loop::Loop});
                        return false;
                    }
                    if (isSpeaking(scene, e)) return false;
                    if (g.actors.count(id)) playClip(scene, e, "idle", {.loop = Loop::Loop});
                    return true;
                },
                [&scene, id] {
                    if (const EntityId e = who(scene, id)) stopSpeaking(scene, e);
                },
                "say " + id};
    }
    if (name == "fade") {
        const float to = v.value("to", 0.0f);
        auto from = std::make_shared<float>(0.0f);
        auto begun = std::make_shared<bool>(false);
        return tweenAction(v.value("time", 1.0f), Ease::Linear, [to, from, begun](float k) {
            if (!*begun) *from = g.fade, *begun = true;
            g.fade = *from + (to - *from) * k;
        }, "fade");
    }
    if (name == "title") {
        const std::string text = v.value("text", std::string()), sub = v.value("sub", std::string());
        const float time = v.value("time", 3.0f);
        return callAction([text, sub, time] {
            g.title = text, g.sub = sub, g.titleLeft = time, g.titleTime = time;
        }, "title");
    }
    if (name == "letterbox") return callAction([on = v.get<bool>()] { g.letterbox = on; }, "letterbox");
    if (name == "flag") return callAction([&scene, f = v.get<std::string>()] { scene.flags.insert(f); }, "flag");
    if (name == "remove") {
        return callAction([&scene, id = v.get<std::string>()] {
            if (const auto it = g.actors.find(id); it != g.actors.end()) {
                scene.registry.destroy(it->second);
                g.actors.erase(it);
            }
        }, "remove");
    }
    log::warn("cutscene {}: unknown verb '{}'", g.name, name);
    return callAction([] {}, "unknown " + name);
}

void removeActors(Scene& scene) {
    for (const auto& [id, e] : g.actors) scene.registry.destroy(e);
    g.actors.clear();
}

} // namespace

bool playCutscene(Scene& scene, const std::string& name, const Camera& from, std::string& error) {
    bool ok = false;
    const std::string text = readTextAsset("assets/cutscenes/" + name + ".json", &ok);
    if (!ok) {
        error = "no assets/cutscenes/" + name + ".json";
        return false;
    }
    const json j = json::parse(text, nullptr, false);
    if (j.is_discarded() || !j.contains("steps") || !j["steps"].is_array()) {
        error = name + ".json: not valid JSON with a \"steps\" list";
        return false;
    }
    if (g.active) stopCutscene(scene);
    g = Playing{};
    g.name = name;
    g.camera = from;
    g.active = true;
    for (const json& step : j["steps"]) {
        bool first = true;
        for (auto it = step.begin(); it != step.end(); ++it) {
            SeqAction a = verb(scene, it.key(), it.value());
            if (first) g.seq.then(std::move(a));
            else g.seq.with(std::move(a));
            first = false;
        }
    }
    log::info("cutscene {}: {} steps", name, g.seq.stepCount());
    return true;
}

bool cutsceneActive() { return g.active; }

void stopCutscene(Scene& scene) {
    if (!g.active) return;
    g.seq.skip();
    removeActors(scene);
    g.active = false;
}

void cutsceneSystem(Scene& scene, float dt, bool skip) {
    if (!g.active) return;
    if (skip) g.seq.skip();
    else g.seq.update(dt);
    g.titleLeft = std::max(0.0f, g.titleLeft - dt);
    if (g.seq.finished()) {
        removeActors(scene);
        g.active = false;
    }
}

const Camera& cutsceneCamera() { return g.camera; }

void drawCutscene(Renderer& r) {
    if (!g.active) return;
    const glm::vec2 ui = r.uiSize();
    if (g.letterbox) {
        const float bar = std::floor(ui.y * 0.1f);
        r.drawRect(0, 0, ui.x, bar, {0, 0, 0, 1});
        r.drawRect(0, ui.y - bar, ui.x, bar, {0, 0, 0, 1});
        r.drawText(ui.x - textWidth("Space: skip") - 6.0f, ui.y - bar * 0.5f - 6.0f, "Space: skip", {0.5f, 0.5f, 0.5f, 1});
    }
    if (g.fade > 0.0f) r.drawRect(0, 0, ui.x, ui.y, {0, 0, 0, std::min(1.0f, g.fade)});
    if (g.titleLeft > 0.0f && !g.title.empty()) {
        // Fades in over the first second and out over the last.
        const float a = std::min({1.0f, (g.titleTime - g.titleLeft) / 1.0f, g.titleLeft / 1.0f});
        const float y = ui.y * 0.4f;
        r.drawText(std::floor((ui.x - textWidth(g.title)) * 0.5f), y, g.title, {1.0f, 0.85f, 0.45f, a});
        if (!g.sub.empty()) r.drawText(std::floor((ui.x - textWidth(g.sub)) * 0.5f), y + 16.0f, g.sub, {0.8f, 0.8f, 0.8f, a});
    }
}

std::string cutsceneName() { return g.active ? g.name : std::string(); }
int cutsceneStep() { return g.active ? g.seq.step() : -1; }

} // namespace dangine
