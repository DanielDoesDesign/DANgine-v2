#include "rigs.h"

#include "player.h"
#include "prefabs.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <format>

using dangine::Entity;

namespace {

int g_eventsFired = 0;               // every clip event since start (watch rig_events)
Entity g_lastRig = dangine::kNoEntity; // the rig last spawned or played on (watch rig_time)

// The pose sampler of one Animator: its clip, crossfaded from the old pose.
dangine::BoneTRS sampleFaded(const Animator& a, std::string_view bone) {
    const dangine::BoneTRS now = a.player.sample(bone);
    if (a.fadeTime <= 0.0f || a.fade >= a.fadeTime) return now;
    dangine::BoneTRS from{};
    for (const auto& [name, trs] : a.fadeFrom) {
        if (name == bone) from = trs;
    }
    return dangine::mix(from, now, a.fade / a.fadeTime);
}

Entity nearestRig(GameContext& ctx) {
    const glm::vec3 at = ctx.player->body().position;
    Entity best = dangine::kNoEntity;
    float bestD = 1e30f;
    ctx.scene.registry.each<RigVisual, Transform>([&](Entity e, RigVisual&, Transform& t) {
        const float d = glm::length(t.position - at);
        if (d < bestD) bestD = d, best = e;
    });
    return best;
}

} // namespace

const RigAsset* loadRig(GameContext& ctx, const std::string& path) {
    auto& slot = ctx.assets.rigs[path];
    if (slot) return slot->meshes.empty() ? nullptr : slot.get();
    slot = std::make_shared<RigAsset>(); // stays empty if loading fails: one error, not one per spawn
    dangine::Rig rig;
    std::string error;
    if (!dangine::loadBbmodel(path, rig, error)) {
        dangine::log::error("sandbox: rig {}: {}", path, error);
        return nullptr;
    }
    if (rig.parts.empty()) {
        dangine::log::error("sandbox: rig {}: no geometry", path);
        return nullptr;
    }
    dangine::Renderer& r = *ctx.scene.renderer;
    for (const dangine::RigTexture& t : rig.textures) {
        slot->textures.push_back(t.rgba.empty() ? 0 : r.createTexture(t.width, t.height, t.rgba.data()));
    }
    for (const dangine::RigPart& part : rig.parts) {
        dangine::MeshData mesh = part.mesh; // face shading as for moving models (lit by a per-draw tint)
        for (dangine::Vertex& v : mesh.vertices) {
            const float k = v.normal.y > 0.5f ? 1.0f : v.normal.y < -0.5f ? 0.5f : std::abs(v.normal.x) > 0.5f ? 0.85f : 0.72f;
            v.color = glm::vec4(k, k, k, 1.0f);
        }
        slot->meshes.push_back(r.createMesh(mesh));
    }
    slot->rig = std::move(rig);
    return slot.get();
}

const dangine::ClipLibrary* loadAnimLibrary(GameContext& ctx, const std::string& path) {
    auto& slot = ctx.assets.animLibraries[path];
    if (slot) return slot->clips.empty() ? nullptr : slot.get();
    slot = std::make_shared<dangine::ClipLibrary>();
    std::string error;
    if (!dangine::loadBbmodelClips(path, *slot, error)) dangine::log::error("sandbox: animation library {}: {}", path, error);
    return slot->clips.empty() ? nullptr : slot.get();
}

void drawRig(dangine::Renderer& r, const RigAsset& asset, const Animator* animator, const glm::mat4& world,
             const glm::vec4& tint) {
    thread_local std::vector<glm::mat4> pose;
    const dangine::Rig& rig = asset.rig;
    dangine::BoneSampler sampler;
    if (animator) sampler = [&](int bone) { return animatorSample(*animator, rig.bones[static_cast<std::size_t>(bone)].name); };
    dangine::poseRig(rig, sampler, pose);
    for (std::size_t i = 0; i < rig.parts.size(); ++i) {
        const dangine::RigPart& part = rig.parts[i];
        const dangine::TextureHandle tex = part.texture >= 0 ? asset.textures[static_cast<std::size_t>(part.texture)] : 0;
        r.drawMesh(asset.meshes[i], tex, world * dangine::partMatrix(pose, part), tint);
    }
}

void rigBounds(const RigAsset& rig, glm::vec3& lo, glm::vec3& hi) {
    lo = rig.rig.boundsMin;
    hi = rig.rig.boundsMax;
}

const dangine::Clip* findClip(GameContext& ctx, Entity e, std::string_view name) {
    if (const RigVisual* v = ctx.scene.registry.get<RigVisual>(e); v && v->rig) {
        if (const dangine::Clip* c = v->rig->rig.clips.find(name)) return c;
    }
    if (const Animator* a = ctx.scene.registry.get<Animator>(e); a && a->library) return a->library->find(name);
    return nullptr;
}

bool playClip(GameContext& ctx, Entity e, std::string_view name, const ClipOptions& options) {
    const dangine::Clip* clip = findClip(ctx, e, name);
    if (!clip) return false;
    if (!ctx.scene.registry.has<Animator>(e)) ctx.scene.registry.add<Animator>(e);
    Animator& a = *ctx.scene.registry.get<Animator>(e);
    // Remember the pose being left, for the crossfade.
    a.fadeFrom.clear();
    if (options.fade > 0.0f && a.player.clip()) {
        for (const dangine::Channel& ch : a.player.clip()->channels) a.fadeFrom.push_back({ch.target, sampleFaded(a, ch.target)});
    }
    a.fade = 0.0f;
    a.fadeTime = a.fadeFrom.empty() ? 0.0f : options.fade;
    a.owned.reset();
    if (options.loop && *options.loop != clip->loop) {
        auto copy = std::make_shared<dangine::Clip>(*clip);
        copy->loop = *options.loop;
        a.owned = copy;
        clip = copy.get();
    }
    a.player.play(clip, options.speed, options.start);
    a.clip = std::string(name);
    a.events.clear();
    if (ctx.scene.registry.has<RigVisual>(e)) g_lastRig = e;
    return true;
}

void stopClip(GameContext& ctx, Entity e) {
    if (Animator* a = ctx.scene.registry.get<Animator>(e)) {
        a->player.stop();
        a->clip.clear();
        a->owned.reset();
        a->fadeFrom.clear();
        a->fadeTime = 0.0f;
    }
}

bool clipFinished(GameContext& ctx, Entity e) {
    const Animator* a = ctx.scene.registry.get<Animator>(e);
    return !a || !a->player.clip() || a->player.finished();
}

bool clipEvent(GameContext& ctx, Entity e, std::string_view name) {
    const Animator* a = ctx.scene.registry.get<Animator>(e);
    return a && std::any_of(a->events.begin(), a->events.end(), [&](const dangine::ClipEvent& ev) { return ev.name == name; });
}

dangine::BoneTRS animatorSample(const Animator& a, std::string_view bone) { return sampleFaded(a, bone); }

void animatorSystem(GameContext& ctx, float dt) {
    ctx.scene.registry.each<Animator>([&](Entity e, Animator& a) {
        a.events.clear();
        if (ctx.scene.registry.has<Asleep>(e)) return; // far away: its clip pauses (sleep.h)
        if (a.fadeTime > 0.0f) a.fade = std::min(a.fade + dt, a.fadeTime);
        if (!a.player.playing()) return;
        a.player.update(dt, [&](const dangine::ClipEvent& ev) {
            a.events.push_back(ev);
            ++g_eventsFired;
        });
    });
}

bool setRig(GameContext& ctx, Entity e, const std::string& path) {
    const RigAsset* rig = loadRig(ctx, path);
    if (!rig) return false;
    stopClip(ctx, e);
    if (RigVisual* v = ctx.scene.registry.get<RigVisual>(e)) v->rig = rig;
    else ctx.scene.registry.add<RigVisual>(e, {rig});
    if (!ctx.scene.registry.has<Animator>(e)) ctx.scene.registry.add<Animator>(e);
    return true;
}

void applyRigParams(GameContext& ctx, Entity e, const nlohmann::json& params) {
    if (!ctx.scene.registry.has<RigVisual>(e) || !params.is_object()) return;
    if (params.contains("model") && params["model"].is_string()) setRig(ctx, e, params["model"].get<std::string>());
    if (params.contains("clip") && params["clip"].is_string()) {
        const std::string clip = params["clip"].get<std::string>();
        if (!clip.empty() && !playClip(ctx, e, clip, {.loop = dangine::Loop::Loop, .fade = 0.0f})) {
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
                       if (!setRig(*c, e, a[1])) {
                           c->scene.registry.destroy(e);
                           out += std::format("cannot load {} (see the log)\n", a[1]);
                           return;
                       }
                       g_lastRig = e;
                       if (a.size() > 2 && !playClip(*c, e, a[2], {.loop = dangine::Loop::Loop, .fade = 0.0f})) {
                           out += std::format("no clip '{}'\n", a[2]);
                       }
                       out += std::format("spawned rig #{} at ({:.1f}, {:.1f}, {:.1f}) clips:", e, at.x, at.y, at.z);
                       for (const dangine::Clip& clip : c->scene.registry.get<RigVisual>(e)->rig->rig.clips.clips) out += " " + clip.name;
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
                           const Animator* an = c->scene.registry.get<Animator>(e);
                           out += std::format("rig #{}: {} t={:.2f}\n", e, an && !an->clip.empty() ? an->clip : "(none)",
                                              an ? an->player.time() : 0.0f);
                           return;
                       }
                       if (a[1] == "stop") {
                           stopClip(*c, e);
                           out += "stopped\n";
                           return;
                       }
                       ClipOptions o;
                       if (a.size() > 2) {
                           if (a[2] == "once") o.loop = dangine::Loop::Once;
                           else if (a[2] == "loop") o.loop = dangine::Loop::Loop;
                           else if (a[2] == "hold") o.loop = dangine::Loop::Hold;
                       }
                       if (a.size() > 3) o.speed = std::stof(a[3]);
                       if (!playClip(*c, e, a[1], o)) {
                           out += std::format("rig #{} has no clip '{}'; clips:", e, a[1]);
                           for (const dangine::Clip& clip : c->scene.registry.get<RigVisual>(e)->rig->rig.clips.clips) out += " " + clip.name;
                           out += "\n";
                           return;
                       }
                       g_lastRig = e;
                       out += std::format("rig #{} plays {}\n", e, a[1]);
                   });
    dangine::watch("rig_count", [c] { return static_cast<double>(c->scene.registry.count<RigVisual>()); }, "animated models (rigs) in the level");
    dangine::watch("rig_time", [c] {
        const Animator* a = c->scene.registry.get<Animator>(g_lastRig);
        return a && a->player.clip() ? static_cast<double>(a->player.time()) : -1.0;
    }, "clip time (s) of the rig last spawned or played on (-1 none)");
    dangine::watch("rig_finished", [c] { return clipFinished(*c, g_lastRig) ? 1.0 : 0.0; },
                   "1 when the rig last played on has no clip running");
    dangine::watch("rig_events", [] { return static_cast<double>(g_eventsFired); }, "clip events fired since start (all animators)");
}
