#pragma once
// Animated Blockbench models (rigs): loading them through the Scene's asset cache, playing clips on
// entities, the system that advances them, and their drawing.
//
//   setRig(scene, e, "assets/models/rigs/totem.bbmodel");
//   playClip(scene, e, "wave", {.loop = Loop::Once});
//   ... each update: animatorSystem(scene, dt);
//   if (clipEvent(scene, e, "hit")) ...;                 // fired during this update
//   if (clipFinished(scene, e)) playClip(scene, e, "idle");
//
// An Animator works without a RigVisual too (a view-model weapon can sample its "grip" bone with
// animatorSample). The components are in components.h.
#include <dangine/components.h>
#include <dangine/scene.h>

#include <optional>
#include <string>
#include <string_view>

namespace dangine {

// How playClip starts a clip.
struct ClipOptions {
    std::optional<Loop> loop; // default: the clip's own mode
    float speed = 1.0f;
    float start = 0.0f; // seconds into the clip
    float fade = 0.12f; // crossfade from the previous pose (seconds); 0 = cut
};

// The rig at `path` (a .bbmodel, relative to the executable), loaded once. nullptr if it fails (logged once); kept in scene.assets.
const RigAsset* loadRig(Scene& scene, const std::string& path);
// An animation-only .bbmodel (its clips, no meshes), loaded once. nullptr if it fails.
const ClipLibrary* loadAnimLibrary(Scene& scene, const std::string& path);

// Gives `e` a RigVisual of `path` and an Animator (kept if it has one). False if the rig fails to load.
bool setRig(Scene& scene, EntityId e, const std::string& path);
// A level entity's rig params: "model" (a .bbmodel path) and "clip" (played looping). Only on a RigVisual.
void applyRigParams(Scene& scene, EntityId e, const nlohmann::json& params);
// Finds `name` among the entity's clips (rig, then its Animator's library). nullptr if none.
const Clip* findClip(Scene& scene, EntityId e, std::string_view name);
// Starts clip `name` on `e` (adds an Animator if missing). False if no such clip (nothing changes).
bool playClip(Scene& scene, EntityId e, std::string_view name, const ClipOptions& options = {});
// Stops whatever plays (the rig returns to its rest pose).
void stopClip(Scene& scene, EntityId e);
// True when nothing plays on `e`: no Animator, no clip, or a Once clip reached its end.
bool clipFinished(Scene& scene, EntityId e);
// True if an event named `name` fired on `e` during the last animatorSystem step.
bool clipEvent(Scene& scene, EntityId e, std::string_view name);
// A bone's offset from rest right now (clip sample, crossfaded). Identity without an Animator.
BoneTRS animatorSample(const Animator& a, std::string_view bone);

// Advances every Animator by dt (asleep entities pause), collecting the events each crossed into Animator::events.
void animatorSystem(Scene& scene, float dt);

// Draws one rig: `world` places the model (its feet at the origin), `tint` multiplies every part.
void drawRig(Renderer& r, const RigAsset& rig, const Animator* animator, const glm::mat4& world,
             const glm::vec4& tint);
// The rig's rest-pose bounds in model space (metres).
void rigBounds(const RigAsset& rig, glm::vec3& lo, glm::vec3& hi);

// Clip events fired since start, over all animators (watch rig_events).
int rigEventsFired();
// The rig a clip was last played on (or set with setLastRig): the console's and watches' "current rig".
EntityId lastRig();
void setLastRig(EntityId e);

} // namespace dangine
