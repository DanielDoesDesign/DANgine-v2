#pragma once
// Animated Blockbench models (rigs) in the sandbox: the components that show and move them, the
// helpers other features call to play clips, the system that advances them, and their drawing.
//
//   const Entity e = spawnPrefab(ctx, "rig", at);       // or "rig" in a level file: {"model", "clip"}
//   playClip(ctx, e, "wave", {.loop = dangine::Loop::Once});
//   ... each update: animatorSystem(ctx, dt);
//   if (clipEvent(ctx, e, "hit")) ...;                   // fired during this update
//   if (clipFinished(ctx, e)) playClip(ctx, e, "idle");
//
// A RigAsset (game_context.h) is loaded once per path and shared. An Animator works without a
// RigVisual too (a view-model weapon can sample its "grip" bone with animatorSample).
#include "game_context.h"

#include <nlohmann/json.hpp>

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Draws a rig at the entity's transform, posed by the entity's Animator (rest pose without one).
struct RigVisual {
    const RigAsset* rig = nullptr;
    glm::vec3 tint{1.0f}; // multiplies the lit colour
};

// Plays clips on an entity: the rig's own clips, then those of `library` (a shared animation
// library such as assets/anims/weapon_attacks.bbmodel).
struct Animator {
    dangine::ClipPlayer player;
    std::string clip;                              // name of the clip playing ("" = none)
    const dangine::ClipLibrary* library = nullptr; // searched after the rig's clips; may be null
    std::shared_ptr<const dangine::Clip> owned;    // a copy when the loop mode was overridden
    std::vector<dangine::ClipEvent> events;        // fired during the last animatorSystem step
    // Crossfade: the pose when the clip changed (per bone the old clip moved), faded out over `fadeTime`.
    std::vector<std::pair<std::string, dangine::BoneTRS>> fadeFrom;
    float fade = 0.0f, fadeTime = 0.0f; // fade runs 0 -> fadeTime
};

// How playClip starts a clip.
struct ClipOptions {
    std::optional<dangine::Loop> loop; // default: the clip's own mode
    float speed = 1.0f;
    float start = 0.0f; // seconds into the clip
    float fade = 0.12f; // crossfade from the previous pose (seconds); 0 = cut
};

// The rig at `path` (a .bbmodel, relative to the executable), loaded once. nullptr if it fails (logged once).
const RigAsset* loadRig(GameContext& ctx, const std::string& path);
// An animation-only .bbmodel (its clips, no meshes), loaded once. nullptr if it fails.
const dangine::ClipLibrary* loadAnimLibrary(GameContext& ctx, const std::string& path);

// Gives `e` a RigVisual of `path` and an Animator (kept if it has one). False if the rig fails to load.
bool setRig(GameContext& ctx, dangine::Entity e, const std::string& path);
// Finds `name` among the entity's clips (rig, then its Animator's library). nullptr if none.
const dangine::Clip* findClip(GameContext& ctx, dangine::Entity e, std::string_view name);
// Starts clip `name` on `e` (adds an Animator if missing). False if no such clip (nothing changes).
bool playClip(GameContext& ctx, dangine::Entity e, std::string_view name, const ClipOptions& options = {});
// Stops whatever plays (the rig returns to its rest pose).
void stopClip(GameContext& ctx, dangine::Entity e);
// True when nothing plays on `e`: no Animator, no clip, or a Once clip reached its end.
bool clipFinished(GameContext& ctx, dangine::Entity e);
// True if an event named `name` fired on `e` during the last animatorSystem step.
bool clipEvent(GameContext& ctx, dangine::Entity e, std::string_view name);
// A bone's offset from rest right now (clip sample, crossfaded). Identity without an Animator.
dangine::BoneTRS animatorSample(const Animator& a, std::string_view bone);

// Advances every Animator by dt, collecting the events each crossed into Animator::events.
void animatorSystem(GameContext& ctx, float dt);

// Draws one rig: `world` places the model (its feet at the origin), `tint` multiplies every part.
void drawRig(dangine::Renderer& r, const RigAsset& rig, const Animator* animator, const glm::mat4& world,
             const glm::vec4& tint);
// The rig's rest-pose bounds in model space (metres).
void rigBounds(const RigAsset& rig, glm::vec3& lo, glm::vec3& hi);

// The "rig" prefab's level-file params: "model" (a .bbmodel path) and "clip" (played looping).
void applyRigParams(GameContext& ctx, dangine::Entity e, const nlohmann::json& params);
// The default model of the "rig" prefab.
inline constexpr const char* kDefaultRig = "assets/models/rigs/totem.bbmodel";

// Console commands (rig_spawn, rig_play) and watches (rig_count, rig_time, rig_events).
void registerRigCommands(GameContext& ctx);
