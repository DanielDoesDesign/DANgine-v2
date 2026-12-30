#pragma once
// Core components: plain data, no behaviour, used by the engine's systems (drawing, lighting,
// movement, streaming, rigs) and by any game. An entity is whatever set of these it has; games add
// their own components next to these. Add a feature by adding a component and a system, not by
// subclassing.
#include <dangine/anim.h>
#include <dangine/assets.h>
#include <dangine/collision.h>
#include <dangine/player_controller.h>
#include <dangine/renderer.h>

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace dangine {

// What it is (prefab name), for tools, logs and messages.
struct Name {
    std::string kind;
};

// Spawned from the level file's "entities" list, at this index (the level editor edits it).
struct LevelRef {
    int index = -1;
};

// Where an entity stands: position, yaw, scale and tilt.
struct Transform {
    glm::vec3 position{0.0f}; // feet / base
    float yawDeg = 0.0f;
    glm::vec3 scale{1.0f};
    // Tilt after the yaw (the editor's rotate rings; level params "pitch" / "roll"): about the local
    // x axis, then the local z. Drawn models and rigs follow; colliders stay upright.
    float pitchDeg = 0.0f, rollDeg = 0.0f;
};

// A tool's own entity (the editor's cameras): not part of the level, left out of entity lists.
struct ToolOnly {};

// Not drawn (sprites, models, rigs, blob shadows), with every child below it: a body hidden while
// dead (Squadfare's agent.gd body.visible = false). It still collides and updates.
struct Hidden {};

// Hidden in the editor's view (the scene tree's eye, docs/engine/scene_tree.md): drawn as Hidden is
// (not, with its children), but kept apart from the game's Hidden, never saved, gameplay unchanged.
struct ViewHidden {};

// The game UI panel this entity opens (dangine_ui: assets/ui/panels/<name>.rml), so tools can show
// it (the scene tree highlights it). Set by a prefab, or by a level entry's "panel".
struct UiPanel {
    std::string name;
};

// Where a moving entity stood at the previous tick. The game runs in fixed ticks and frames fall
// between them (frameAlpha, app.h): drawing blends this with the Transform. poseSnapshotSystem
// keeps it for everything with a Body; a teleport that should not glide sets it to the Transform.
struct PrevPose {
    glm::vec3 position{0.0f};
    float yawDeg = 0.0f;
};

// Billboard sprite, optionally an animated strip of `frames`.
struct SpriteVisual {
    TextureHandle texture = 0;
    glm::vec2 size{1.0f};
    int frames = 1;
    float fps = 0.0f;
    float lift = 0.0f;  // height above the transform
    float bob = 0.0f;   // up/down amplitude
    float phase = 0.0f; // desync identical props
    float minLight = 0.0f; // never darker than this (glinting pickups)
    bool fullbright = false; // ignores lighting (flames)
    SpriteFacing facing = SpriteFacing::Upright; // or fully camera-facing (renderer.h SpriteStyle)
    float depthOffset = 0.0f; // metres toward the camera in depth only (SpriteStyle::depthOffset)
    // A frame a system picks (dangine_sprites8): drawn instead of the strip when it has a width.
    glm::vec4 uvRect{0.0f};
    // A second layer drawn over the first on the same quad (a torso over the legs): 0 for none.
    TextureHandle overlay = 0;
    glm::vec4 overlayUv{0.0f, 0.0f, 1.0f, 1.0f};
    bool smooth = false; // on the smooth sprites stage: smooth while moving, on the texels at rest (SpriteStyle::smooth)
};

// Drawn white for `time` more seconds (the hit flash; flashSystem counts it down, flash() starts it).
struct Flash {
    float time = 0.0f;
};

// A dark disc on the ground under the entity (no shadow maps): found by a ray straight down the
// collision world, up to `drop` metres below the feet; none when nothing is there.
struct BlobShadow {
    float radius = 0.3f;
    float drop = 4.0f;
};

// An entity's own hitbox for picking (the editor's Select, probeRay, entityBounds), local to it (its
// world transform applies: yaw, tilt, scale), in place of the box of what it draws. Agents get one
// from their body; anything whose look cannot be measured (a sprite sheet, a probed mob) carries one.
struct PickBox {
    glm::vec3 min{-0.3f, 0.0f, -0.3f}, max{0.3f, 1.0f, 0.3f};
};

// A model drawn at the transform. Static models get per-instance baked lighting; moving ones
// are tinted with the light at their position every frame.
// A mesh drawn with one flat colour (lit as moving models are), usually a primitive (primitives.h).
// Its local bounds make it a hitbox for the editor's selection (entityBounds).
struct Draw3D {
    MeshHandle mesh = 0;
    MeshHandle litMesh = 0; // white, for Renderer::drawMeshLit (levels lit by their environment); 0: mesh
    glm::vec3 colour{1.0f};
    glm::vec3 boundsMin{0.0f}, boundsMax{0.0f}; // the mesh's, in the entity's own space
    float coverage = 1.0f; // below 1: see-through by dithering (Renderer::drawMeshDithered)
    float opacity = 1.0f;  // below 1: truly see-through, alpha blended (WorldStage::drawMeshBlended)
};

// A model's baked stand-in (ModelVisual::smooth): an 8-direction sheet (render_vehicle_sheet.py, the
// characters' sheet format) shown instead of the model while it stands upright and the camera looks
// down at the angle the sheet was rendered at. Filled by whoever loads the sheet (vehicles::setStandIn).
struct ModelStandIn {
    TextureHandle texture = 0;
    std::array<glm::vec4, 8> uv{}; // a cell per direction, clockwise from up (its back to the camera), as sprites8::Dir
    glm::vec2 size{0.0f};          // a cell in metres
    float lift = 0.0f;             // metres from the origin (the pivot) to the cell's bottom edge (negative: below)
    float cameraPitchDeg = -30.0f; // the camera's pitch it was rendered at
};

struct ModelVisual {
    const ModelAsset* model = nullptr;
    std::vector<MeshHandle> baked; // static only: one lit mesh per part
    float lift = 0.0f, bob = 0.0f; // metres off the ground, and up-down sway (pickups)
    float spin = 0.0f;             // degrees per second about the vertical (pickups)
    glm::vec3 tint{1.0f};          // multiplies the lit colour (> 1 glows: lamps)
    // Drawn on the smooth sprites stage (B2) as a sprite, gliding while it moves and on the texels at rest
    // (engine/src/scene/model_standin.h): its stand-in sheet's frame while upright (pitch and roll within
    // r_standin_tilt degrees, the camera at the sheet's pitch), else the model rendered live each frame into
    // a small picture of its own at the world's texel size. Fast things (vehicles) are drawn so; without a
    // picture to upscale (no smooth stage) the model is drawn as usual. r_standin_debug tags each SHEET or LIVE.
    bool smooth = false;
    ModelStandIn standIn;
};

// Light at the entity (static, sampled once after the lighting bake).
struct LitTint {
    glm::vec3 light{1.0f};
};

// Casts baked light into the level.
// A light: a point light shining every way, or a spot light, a cone turned by the entity's yaw and
// tilted down by pitchDeg. Lit meshes (MeshData::lit) are shaded by the nearest ones each frame
// (drawLevel); the entities' light (lightingSystem) takes them as points.
enum class LightKind : std::uint8_t { Point, Spot };
struct LightSource {
    glm::vec3 color{1.4f, 0.85f, 0.4f};
    float radius = 8.5f;
    float height = 1.4f;
    LightKind kind = LightKind::Point;
    float intensity = 1.0f;
    float pitchDeg = 50.0f;  // spot: below the horizontal (90 straight down)
    float coneDeg = 30.0f;   // spot: the cone's half angle
    float softness = 0.35f;  // spot: the share of the cone's edge that fades
    bool nightOnly = false;  // shines only as the day/night cycle's daylight fades (environment.h)
};

// Blocks movement (added to the static collision world at spawn).
struct Solid {
    AABB box;
};

// Colour multiplier on top of lighting (variants of one model or sprite).
struct Tint {
    glm::vec3 color{1.0f};
};

// Something the player can use (the use key) when near and facing it.
struct Interactable {
    std::string prompt; // shown on the HUD, e.g. "Drink from the well"
    std::string action; // "heal" or "shop"
    float radius = 2.4f;
    // > 0: a small target (a button) used only when the view ray passes within this many
    // metres of its position; the closest to the ray wins over the usual nearest-in-front.
    float aim = 0.0f;
};

// Where the scene's sound is heard from (audio.h's listener), each frame at this entity's world
// position: on a child of the player, at the player. Only the first entity carrying one counts;
// with none, the drawn camera hears (Godot's way: its camera is the listener). `cameraFacing`: turned
// as the drawn camera, so left and right on screen are left and right in the ears; else as the entity.
struct AudioListener {
    bool cameraFacing = true;
};

// Moves with the engine's character physics (gravity, collide-and-slide), driven by
// a PlayerInput that an AI, a script or anything else fills in.
struct Body {
    PlayerController controller;
    PlayerMoveSettings settings;
    PlayerInput input;
};

// Walking into `trigger` takes the player to `level`, at that level's spawn point `spawn`.
struct Portal {
    std::string level;
    std::string spawn = "start";
    AABB trigger;
    std::string message; // logged on the way through
    std::optional<glm::vec3> approach; // a point outside the doorway; the walk grid is kept open to it
};

// A Portal that stays shut until the world flag is set (Scene::flags; the sandbox opens its dungeons in order).
struct Sealed {
    std::string flag;
    std::string message; // said when the player tries the door
    float cooldown = 0.0f;
};

// Squash and stretch from vertical speed (a Body's: the sandbox's slimes).
struct Squash {
    float amount = 0.06f;
};

// A person to talk to (E): dialogue, conversations and quests find it by `id`.
struct Npc {
    std::string id;
    std::string name; // shown before their lines
};

// Far from the player: its costly per-frame systems (brain, body, animator, attacks) skip it.
// Set and cleared by the sleep system.
struct Asleep {};

// The level's spawn point object ("player_start" entity): the player arrives on it, facing its front
// (+z at yaw 0, like every model). Selected, moved and turned in the editor like any entity.
struct PlayerStart {};

// The dungeon area (World::areas id) an entity stands in, kept up to date as it moves; -1: none
// (outdoors, or above every area). Drawing and sleeping follow area visibility (STREAMING.md stage 3).
struct InArea {
    int area = -1;
};

// Draws a rig at the entity's transform, posed by the entity's Animator (rest pose without one).
struct RigVisual {
    const RigAsset* rig = nullptr;
    glm::vec3 tint{1.0f}; // multiplies the lit colour
};

// Plays clips on an entity: the rig's own clips, then those of `library` (a shared animation
// library such as assets/anims/weapon_attacks.bbmodel).
struct Animator {
    ClipPlayer player;
    std::string clip;                              // name of the clip playing ("" = none)
    const ClipLibrary* library = nullptr; // searched after the rig's clips; may be null
    std::shared_ptr<const Clip> owned;    // a copy when the loop mode was overridden
    std::vector<ClipEvent> events;        // fired during the last animatorSystem step
    // Crossfade: the pose when the clip changed (per bone the old clip moved), faded out over `fadeTime`.
    std::vector<std::pair<std::string, BoneTRS>> fadeFrom;
    float fade = 0.0f, fadeTime = 0.0f; // fade runs 0 -> fadeTime
};

} // namespace dangine
