#include "rigs.h"

#include "player.h"
#include "prefabs.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <format>

using dangine::Entity;

namespace {

Entity nearestRig(GameContext& ctx) {
    const glm::vec3 at = ctx.player->body().position;
    Entity best = dangine::kNoEntity;
    float bestD = 1e30f;
    ctx.scene.registry.each<dangine::RigVisual, dangine::Transform>([&](Entity e, dangine::RigVisual&, dangine::Transform& t) {
        const float d = glm::length(t.position - at);
        if (d < bestD) bestD = d, best = e;
    });
    return best;
}

} // namespace

void applyRigParams(GameContext& ctx, Entity e, const nlohmann::json& params) {
    if (!ctx.scene.registry.has<dangine::RigVisual>(e) || !params.is_object()) return;
    if (params.contains("model") && params["model"].is_string()) setRig(ctx.scene, e, params["model"].get<std::string>());
    if (params.contains("clip") && params["clip"].is_string()) {
        const std::string clip = params["clip"].get<std::string>();
        if (!clip.empty() && !playClip(ctx.scene, e, clip, {.loop = dangine::Loop::Loop, .fade = 0.0f})) {
            dangine::log::warn("sandbox: rig: no clip '{}'", clip);
        }
    }
}

void registerRigCommands(GameContext& ctx) {
    using dangine::Console;
    GameContext* c = &ctx;
    Console& con = dangine::console();
    con.addCommand("rig_spawn", "rig_spawn <model.bbmodel> [clip]: an animated model 3 m in front of the player (clip loops)",
                   [c](const Console::Args& a, std::string& out) {
                       if (a.size() < 2) {
                           out += "usage: rig_spawn <model.bbmodel> [clip]\n";
                           return;
                       }
                       const glm::vec3 f = c->player->camera().forward();
                       glm::vec3 at = c->player->body().position + glm::normalize(glm::vec3(f.x, 0.0f, f.z)) * 3.0f;
                       if (c->scene.world.terrain) at.y = c->scene.world.terrain->heightAt(at.x, at.z);
                       const float yaw = glm::degrees(c->player->camera().yaw) + 180.0f; // facing the player
                       const Entity e = spawnPrefab(*c, "rig", at, yaw);
                       if (!setRig(c->scene, e, a[1])) {
                           c->scene.registry.destroy(e);
                           out += std::format("cannot load {} (see the log)\n", a[1]);
                           return;
                       }
                       dangine::setLastRig(e);
                       if (a.size() > 2 && !playClip(c->scene, e, a[2], {.loop = dangine::Loop::Loop, .fade = 0.0f})) {
                           out += std::format("no clip '{}'\n", a[2]);
                       }
                       out += std::format("spawned rig #{} at ({:.1f}, {:.1f}, {:.1f}) clips:", e, at.x, at.y, at.z);
                       for (const dangine::Clip& clip : c->scene.registry.get<dangine::RigVisual>(e)->rig->rig.clips.clips) out += " " + clip.name;
                       out += "\n";
                   });
    con.addCommand("rig_play", "rig_play <clip> [once|loop|hold] [speed]: play a clip on the nearest rig ('stop' stops it)",
                   [c](const Console::Args& a, std::string& out) {
                       const Entity e = nearestRig(*c);
                       if (e == dangine::kNoEntity) {
                           out += "no rig in the level\n";
                           return;
                       }
                       if (a.size() < 2) {
                           const dangine::Animator* an = c->scene.registry.get<dangine::Animator>(e);
                           out += std::format("rig #{}: {} t={:.2f}\n", e, an && !an->clip.empty() ? an->clip : "(none)",
                                              an ? an->player.time() : 0.0f);
                           return;
                       }
                       if (a[1] == "stop") {
                           stopClip(c->scene, e);
                           out += "stopped\n";
                           return;
                       }
                       dangine::ClipOptions o;
                       if (a.size() > 2) {
                           if (a[2] == "once") o.loop = dangine::Loop::Once;
                           else if (a[2] == "loop") o.loop = dangine::Loop::Loop;
                           else if (a[2] == "hold") o.loop = dangine::Loop::Hold;
                       }
                       if (a.size() > 3) o.speed = std::stof(a[3]);
                       if (!playClip(c->scene, e, a[1], o)) {
                           out += std::format("rig #{} has no clip '{}'; clips:", e, a[1]);
                           for (const dangine::Clip& clip : c->scene.registry.get<dangine::RigVisual>(e)->rig->rig.clips.clips) out += " " + clip.name;
                           out += "\n";
                           return;
                       }
                       dangine::setLastRig(e);
                       out += std::format("rig #{} plays {}\n", e, a[1]);
                   });
    dangine::watch("rig_count", [c] { return static_cast<double>(c->scene.registry.count<dangine::RigVisual>()); }, "animated models (rigs) in the level");
    dangine::watch("rig_time", [c] {
        const dangine::Animator* a = c->scene.registry.get<dangine::Animator>(dangine::lastRig());
        return a && a->player.clip() ? static_cast<double>(a->player.time()) : -1.0;
    }, "clip time (s) of the rig last spawned or played on (-1 none)");
    dangine::watch("rig_finished", [c] { return clipFinished(c->scene, dangine::lastRig()) ? 1.0 : 0.0; },
                   "1 when the rig last played on has no clip running");
    dangine::watch("rig_events", [] { return static_cast<double>(dangine::rigEventsFired()); }, "clip events fired since start (all animators)");
}
