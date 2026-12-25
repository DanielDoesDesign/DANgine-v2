#include "cutscene.h"

#include <dangine/dialogue.h>
#include "prefabs.h"
#include "rigs.h"

#include <dangine/files.h>
#include <dangine/log.h>
#include <dangine/sequence.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>

using dangine::Entity;
using json = nlohmann::json;

namespace {

struct Scene {
    std::string name;
    dangine::Sequence seq;
    dangine::Camera camera;
    std::map<std::string, Entity> actors; // spawned by the scene (removed when it ends)
    float fade = 0.0f;                    // 1 = black
    bool letterbox = true;
    std::string title, sub;
    float titleLeft = 0.0f, titleTime = 0.0f;
    bool active = false;
};

Scene g;

glm::vec3 vec3Of(const json& j, glm::vec3 fallback = glm::vec3(0.0f)) {
    if (!j.is_array() || j.size() < 3) return fallback;
    return {j[0].get<float>(), j[1].get<float>(), j[2].get<float>()};
}

dangine::Ease easeOf(const json& j, dangine::Ease fallback) {
    dangine::Ease e = fallback;
    if (j.contains("ease")) dangine::easeFromName(j["ease"].get<std::string>(), e);
    return e;
}

float groundAt(GameContext& ctx, float x, float z) {
    dangine::RayHit hit;
    if (ctx.scene.world.collision.raycast({x, 80.0f, z}, {0.0f, -1.0f, 0.0f}, 200.0f, hit)) return hit.point.y;
    if (ctx.scene.world.terrain) return ctx.scene.world.terrain->heightAt(x, z);
    return 0.0f;
}

Entity who(GameContext& ctx, const std::string& id) {
    if (const auto it = g.actors.find(id); it != g.actors.end()) return it->second;
    return dangine::findSpeaker(ctx.scene, id);
}

// Camera angles that look from `pos` at `look`.
void aim(dangine::Camera& cam, const glm::vec3& pos, const glm::vec3& look) {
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
dangine::SeqAction verb(GameContext& ctx, const std::string& name, const json& v) {
    using dangine::SeqAction;
    if (name == "wait") return dangine::waitAction(v.get<float>());
    if (name == "camera") {
        const glm::vec3 pos = vec3Of(v.value("pos", json()), g.camera.position);
        const glm::vec3 look = vec3Of(v.value("look", json()), pos + g.camera.forward());
        const float time = v.value("time", 0.0f);
        auto from = std::make_shared<dangine::Camera>();
        auto started = std::make_shared<bool>(false);
        dangine::Camera to;
        aim(to, pos, look);
        return dangine::tweenAction(time, easeOf(v, dangine::Ease::InOutQuad), [from, started, to](float k) {
            if (!*started) *from = g.camera, *started = true;
            g.camera.position = from->position + (to.position - from->position) * k;
            g.camera.yaw = from->yaw + wrapAngle(to.yaw - from->yaw) * k;
            g.camera.pitch = from->pitch + (to.pitch - from->pitch) * k;
        }, "camera");
    }
    if (name == "spawn") {
        return dangine::callAction([&ctx, v] {
            const json at = v.value("at", json::array({0, 0}));
            const float x = at[0].get<float>(), z = at[1].get<float>();
            const float y = v.contains("y") ? v["y"].get<float>() : groundAt(ctx, x, z);
            const Entity e = ctx.scene.prefabs.create("rig", {x, y, z}, v.value("yaw", 0.0f));
            if (!e) return;
            setRig(ctx.scene, e, v.value("model", std::string("assets/models/bb/actor.bbmodel")));
            if (v.contains("clip")) playClip(ctx.scene, e, v["clip"].get<std::string>(), {.loop = dangine::Loop::Loop});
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
        const auto place = [&ctx, id, dest, start, then](float k, bool end) {
            const Entity e = who(ctx, id);
            dangine::Transform* tr = e ? ctx.scene.registry.get<dangine::Transform>(e) : nullptr;
            if (!tr) return;
            const glm::vec2 p = *start + (dest - *start) * k;
            tr->position = {p.x, groundAt(ctx, p.x, p.y), p.y};
            if (end && !then.empty()) playClip(ctx.scene, e, then, {.loop = dangine::Loop::Loop});
        };
        return {[&ctx, id, dest, time, clip, start, begun, t, place](float dt) {
                    const Entity e = who(ctx, id);
                    dangine::Transform* tr = e ? ctx.scene.registry.get<dangine::Transform>(e) : nullptr;
                    if (!tr) return true;
                    if (!*begun) {
                        *begun = true;
                        *start = {tr->position.x, tr->position.z};
                        const glm::vec2 d = dest - *start;
                        if (glm::length(d) > 1e-3f) tr->yawDeg = glm::degrees(std::atan2(d.x, d.y));
                        playClip(ctx.scene, e, clip, {.loop = dangine::Loop::Loop});
                    }
                    *t += dt;
                    const float k = std::min(1.0f, *t / time);
                    place(k, k >= 1.0f);
                    return k >= 1.0f;
                },
                [&ctx, id, dest, start, begun, place] {
                    if (!*begun) {
                        const Entity e = who(ctx, id);
                        if (const dangine::Transform* tr = e ? ctx.scene.registry.get<dangine::Transform>(e) : nullptr) *start = {tr->position.x, tr->position.z};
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
        return dangine::tweenAction(v.value("time", 0.4f), dangine::Ease::InOutQuad, [&ctx, id, yaw, from, begun](float k) {
            dangine::Transform* tr = ctx.scene.registry.get<dangine::Transform>(who(ctx, id));
            if (!tr) return;
            if (!*begun) *from = tr->yawDeg, *begun = true;
            tr->yawDeg = *from + glm::degrees(wrapAngle(glm::radians(yaw - *from))) * k;
        }, "turn " + id);
    }
    if (name == "anim") {
        const std::string id = v.value("id", std::string()), clip = v.value("clip", std::string());
        const bool loop = v.value("loop", false), wait = v.value("wait", false);
        auto begun = std::make_shared<bool>(false);
        return {[&ctx, id, clip, loop, wait, begun](float) {
                    const Entity e = who(ctx, id);
                    if (!*begun) {
                        *begun = true;
                        playClip(ctx.scene, e, clip, {.loop = loop ? dangine::Loop::Loop : dangine::Loop::Once});
                    }
                    return !wait || loop || clipFinished(ctx.scene, e);
                },
                [] {}, "anim " + id};
    }
    if (name == "say") {
        const std::string id = v.value("id", std::string());
        std::vector<std::string> lines;
        if (v["text"].is_array()) for (const json& l : v["text"]) lines.push_back(l.get<std::string>());
        else lines.push_back(v.value("text", std::string()));
        dangine::SayOptions opt;
        opt.name = v.value("name", std::string());
        auto begun = std::make_shared<bool>(false);
        return {[&ctx, id, lines, opt, begun](float) {
                    const Entity e = who(ctx, id);
                    if (!e) return true;
                    if (!*begun) {
                        *begun = true;
                        dangine::say(ctx.scene, e, lines, opt);
                        if (g.actors.count(id)) playClip(ctx.scene, e, "talk", {.loop = dangine::Loop::Loop});
                        return false;
                    }
                    if (dangine::isSpeaking(ctx.scene, e)) return false;
                    if (g.actors.count(id)) playClip(ctx.scene, e, "idle", {.loop = dangine::Loop::Loop});
                    return true;
                },
                [&ctx, id] {
                    if (const Entity e = who(ctx, id)) dangine::stopSpeaking(ctx.scene, e);
                },
                "say " + id};
    }
    if (name == "fade") {
        const float to = v.value("to", 0.0f);
        auto from = std::make_shared<float>(0.0f);
        auto begun = std::make_shared<bool>(false);
        return dangine::tweenAction(v.value("time", 1.0f), dangine::Ease::Linear, [to, from, begun](float k) {
            if (!*begun) *from = g.fade, *begun = true;
            g.fade = *from + (to - *from) * k;
        }, "fade");
    }
    if (name == "title") {
        const std::string text = v.value("text", std::string()), sub = v.value("sub", std::string());
        const float time = v.value("time", 3.0f);
        return dangine::callAction([text, sub, time] {
            g.title = text, g.sub = sub, g.titleLeft = time, g.titleTime = time;
        }, "title");
    }
    if (name == "letterbox") return dangine::callAction([on = v.get<bool>()] { g.letterbox = on; }, "letterbox");
    if (name == "flag") return dangine::callAction([&ctx, f = v.get<std::string>()] { ctx.scene.flags.insert(f); }, "flag");
    if (name == "remove") {
        return dangine::callAction([&ctx, id = v.get<std::string>()] {
            if (const auto it = g.actors.find(id); it != g.actors.end()) {
                ctx.scene.registry.destroy(it->second);
                g.actors.erase(it);
            }
        }, "remove");
    }
    dangine::log::warn("cutscene {}: unknown verb '{}'", g.name, name);
    return dangine::callAction([] {}, "unknown " + name);
}

void removeActors(GameContext& ctx) {
    for (const auto& [id, e] : g.actors) ctx.scene.registry.destroy(e);
    g.actors.clear();
}

} // namespace

bool playCutscene(GameContext& ctx, const std::string& name, const dangine::Camera& from, std::string& error) {
    bool ok = false;
    const std::string text = dangine::readTextAsset("assets/cutscenes/" + name + ".json", &ok);
    if (!ok) {
        error = "no assets/cutscenes/" + name + ".json";
        return false;
    }
    const json j = json::parse(text, nullptr, false);
    if (j.is_discarded() || !j.contains("steps") || !j["steps"].is_array()) {
        error = name + ".json: not valid JSON with a \"steps\" list";
        return false;
    }
    if (g.active) stopCutscene(ctx);
    g = Scene{};
    g.name = name;
    g.camera = from;
    g.active = true;
    for (const json& step : j["steps"]) {
        bool first = true;
        for (auto it = step.begin(); it != step.end(); ++it) {
            dangine::SeqAction a = verb(ctx, it.key(), it.value());
            if (first) g.seq.then(std::move(a));
            else g.seq.with(std::move(a));
            first = false;
        }
    }
    dangine::log::info("cutscene {}: {} steps", name, g.seq.stepCount());
    return true;
}

bool cutsceneActive() { return g.active; }

void stopCutscene(GameContext& ctx) {
    if (!g.active) return;
    g.seq.skip();
    removeActors(ctx);
    g.active = false;
}

void cutsceneSystem(GameContext& ctx, float dt, bool skip) {
    if (!g.active) return;
    if (skip) g.seq.skip();
    else g.seq.update(dt);
    g.titleLeft = std::max(0.0f, g.titleLeft - dt);
    if (g.seq.finished()) {
        removeActors(ctx);
        g.active = false;
    }
}

const dangine::Camera& cutsceneCamera() { return g.camera; }

void drawCutscene(dangine::Renderer& r) {
    if (!g.active) return;
    const glm::vec2 ui = r.uiSize();
    if (g.letterbox) {
        const float bar = std::floor(ui.y * 0.1f);
        r.drawRect(0, 0, ui.x, bar, {0, 0, 0, 1});
        r.drawRect(0, ui.y - bar, ui.x, bar, {0, 0, 0, 1});
        r.drawText(ui.x - dangine::textWidth("Space: skip") - 6.0f, ui.y - bar * 0.5f - 6.0f, "Space: skip", {0.5f, 0.5f, 0.5f, 1});
    }
    if (g.fade > 0.0f) r.drawRect(0, 0, ui.x, ui.y, {0, 0, 0, std::min(1.0f, g.fade)});
    if (g.titleLeft > 0.0f && !g.title.empty()) {
        // Fades in over the first second and out over the last.
        const float a = std::min({1.0f, (g.titleTime - g.titleLeft) / 1.0f, g.titleLeft / 1.0f});
        const float y = ui.y * 0.4f;
        r.drawText(std::floor((ui.x - dangine::textWidth(g.title)) * 0.5f), y, g.title, {1.0f, 0.85f, 0.45f, a});
        if (!g.sub.empty()) r.drawText(std::floor((ui.x - dangine::textWidth(g.sub)) * 0.5f), y + 16.0f, g.sub, {0.8f, 0.8f, 0.8f, a});
    }
}

std::string cutsceneName() { return g.active ? g.name : std::string(); }
int cutsceneStep() { return g.active ? g.seq.step() : -1; }
