#include <dangine/rigs.h>

#include <nlohmann/json.hpp>

#include <dangine/log.h>

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <format>

namespace dangine {

namespace {

int g_eventsFired = 0;               // every clip event since start (watch rig_events)
EntityId g_lastRig = kNoEntity; // the rig last spawned or played on (watch rig_time)

// The pose sampler of one Animator: its clip, crossfaded from the old pose.
BoneTRS sampleFaded(const Animator& a, std::string_view bone) {
    const BoneTRS now = a.player.sample(bone);
    if (a.fadeTime <= 0.0f || a.fade >= a.fadeTime) return now;
    BoneTRS from{};
    for (const auto& [name, trs] : a.fadeFrom) {
        if (name == bone) from = trs;
    }
    return mix(from, now, a.fade / a.fadeTime);
}

} // namespace

const RigAsset* loadRig(Scene& scene, const std::string& path) {
    auto& slot = scene.assets.rigs[path];
    if (slot) return slot->meshes.empty() ? nullptr : slot.get();
    slot = std::make_shared<RigAsset>(); // stays empty if loading fails: one error, not one per spawn
    Rig rig;
    std::string error;
    if (!loadBbmodel(path, rig, error)) {
        log::error("rig {}: {}", path, error);
        return nullptr;
    }
    if (rig.parts.empty()) {
        log::error("rig {}: no geometry", path);
        return nullptr;
    }
    Renderer& r = *scene.renderer;
    for (const RigTexture& t : rig.textures) {
        slot->textures.push_back(t.rgba.empty() ? 0 : r.createTexture(t.width, t.height, t.rgba.data()));
    }
    for (const RigPart& part : rig.parts) {
        MeshData mesh = part.mesh; // face shading as for moving models (lit by a per-draw tint)
        for (Vertex& v : mesh.vertices) {
            const float k = v.normal.y > 0.5f ? 1.0f : v.normal.y < -0.5f ? 0.5f : std::abs(v.normal.x) > 0.5f ? 0.85f : 0.72f;
            v.color = glm::vec4(k, k, k, 1.0f);
        }
        slot->meshes.push_back(r.createMesh(mesh));
    }
    slot->rig = std::move(rig);
    return slot.get();
}

const ClipLibrary* loadAnimLibrary(Scene& scene, const std::string& path) {
    auto& slot = scene.assets.animLibraries[path];
    if (slot) return slot->clips.empty() ? nullptr : slot.get();
    slot = std::make_shared<ClipLibrary>();
    std::string error;
    if (!loadBbmodelClips(path, *slot, error)) log::error("animation library {}: {}", path, error);
    return slot->clips.empty() ? nullptr : slot.get();
}

void drawRig(Renderer& r, const RigAsset& asset, const Animator* animator, const glm::mat4& world,
             const glm::vec4& tint) {
    thread_local std::vector<glm::mat4> pose;
    const Rig& rig = asset.rig;
    BoneSampler sampler;
    if (animator) sampler = [&](int bone) { return animatorSample(*animator, rig.bones[static_cast<std::size_t>(bone)].name); };
    poseRig(rig, sampler, pose);
    for (std::size_t i = 0; i < rig.parts.size(); ++i) {
        const RigPart& part = rig.parts[i];
        const TextureHandle tex = part.texture >= 0 ? asset.textures[static_cast<std::size_t>(part.texture)] : 0;
        r.world().drawMesh(asset.meshes[i], tex, world * partMatrix(pose, part), tint);
    }
}

void rigBounds(const RigAsset& rig, glm::vec3& lo, glm::vec3& hi) {
    lo = rig.rig.boundsMin;
    hi = rig.rig.boundsMax;
}

const Clip* findClip(Scene& scene, EntityId e, std::string_view name) {
    if (const RigVisual* v = scene.registry.get<RigVisual>(e); v && v->rig) {
        if (const Clip* c = v->rig->rig.clips.find(name)) return c;
    }
    if (const Animator* a = scene.registry.get<Animator>(e); a && a->library) return a->library->find(name);
    return nullptr;
}

bool playClip(Scene& scene, EntityId e, std::string_view name, const ClipOptions& options) {
    const Clip* clip = findClip(scene, e, name);
    if (!clip) return false;
    if (!scene.registry.has<Animator>(e)) scene.registry.add<Animator>(e);
    Animator& a = *scene.registry.get<Animator>(e);
    // Remember the pose being left, for the crossfade.
    a.fadeFrom.clear();
    if (options.fade > 0.0f && a.player.clip()) {
        for (const Channel& ch : a.player.clip()->channels) a.fadeFrom.push_back({ch.target, sampleFaded(a, ch.target)});
    }
    a.fade = 0.0f;
    a.fadeTime = a.fadeFrom.empty() ? 0.0f : options.fade;
    a.owned.reset();
    if (options.loop && *options.loop != clip->loop) {
        auto copy = std::make_shared<Clip>(*clip);
        copy->loop = *options.loop;
        a.owned = copy;
        clip = copy.get();
    }
    a.player.play(clip, options.speed, options.start);
    a.clip = std::string(name);
    a.events.clear();
    if (scene.registry.has<RigVisual>(e)) g_lastRig = e;
    return true;
}

void stopClip(Scene& scene, EntityId e) {
    if (Animator* a = scene.registry.get<Animator>(e)) {
        a->player.stop();
        a->clip.clear();
        a->owned.reset();
        a->fadeFrom.clear();
        a->fadeTime = 0.0f;
    }
}

bool clipFinished(Scene& scene, EntityId e) {
    const Animator* a = scene.registry.get<Animator>(e);
    return !a || !a->player.clip() || a->player.finished();
}

bool clipEvent(Scene& scene, EntityId e, std::string_view name) {
    const Animator* a = scene.registry.get<Animator>(e);
    return a && std::any_of(a->events.begin(), a->events.end(), [&](const ClipEvent& ev) { return ev.name == name; });
}

BoneTRS animatorSample(const Animator& a, std::string_view bone) { return sampleFaded(a, bone); }

void animatorSystem(Scene& scene, float dt) {
    scene.registry.each<Animator>([&](EntityId e, Animator& a) {
        a.events.clear();
        if (scene.registry.has<Asleep>(e)) return; // far away: its clip pauses (sleep.h)
        if (a.fadeTime > 0.0f) a.fade = std::min(a.fade + dt, a.fadeTime);
        if (!a.player.playing()) return;
        a.player.update(dt, [&](const ClipEvent& ev) {
            a.events.push_back(ev);
            ++g_eventsFired;
        });
    });
}

bool setRig(Scene& scene, EntityId e, const std::string& path) {
    const RigAsset* rig = loadRig(scene, path);
    if (!rig) return false;
    stopClip(scene, e);
    if (RigVisual* v = scene.registry.get<RigVisual>(e)) v->rig = rig;
    else scene.registry.add<RigVisual>(e, {rig});
    if (!scene.registry.has<Animator>(e)) scene.registry.add<Animator>(e);
    return true;
}

int rigEventsFired() { return g_eventsFired; }
EntityId lastRig() { return g_lastRig; }
void setLastRig(EntityId e) { g_lastRig = e; }

void applyRigParams(Scene& scene, EntityId e, const nlohmann::json& params) {
    if (!scene.registry.has<RigVisual>(e) || !params.is_object()) return;
    if (params.contains("model") && params["model"].is_string()) setRig(scene, e, params["model"].get<std::string>());
    if (params.contains("clip") && params["clip"].is_string()) {
        const std::string clip = params["clip"].get<std::string>();
        if (!clip.empty() && !playClip(scene, e, clip, {.loop = Loop::Loop, .fade = 0.0f})) {
            log::warn("rig: no clip '{}'", clip);
        }
    }
}

} // namespace dangine
