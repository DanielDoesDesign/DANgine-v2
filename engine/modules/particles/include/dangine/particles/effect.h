#pragma once
// Particle effects as data (docs/engine/particles.md): an effect is one or more emitters, each
// throwing particles at a rate and / or in a burst from a shape, with a speed, a share of what it is
// attached to's velocity, an orbit, gravity, drag, and size and colour over the particle's life
// (curves), and a trail behind each particle. Saved as assets/effects/<name>.json, read from the
// source tree when the game set one (setSourceAssets), as the data tables. The studio's Effects tab
// edits them; ParticleSystem::start plays one, ParticleSystem::attach ties one to an entity.
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace dangine::particles {

// A value over a particle's life (t 0..1): keys sorted by t, linear between, held past the ends. No
// keys: 1 everywhere.
struct Curve {
    std::vector<glm::vec2> keys; // (t, value)
    float at(float t) const;
};

// A colour over a particle's life: keys sorted by t, linear between. No keys: white.
struct Gradient {
    struct Key {
        float t = 0.0f;
        glm::vec4 colour{1.0f};
    };
    std::vector<Key> keys;
    glm::vec4 at(float t) const;
};

enum class EmitShape { Point, Sphere, Disc }; // a point; in / on a ball; in / on a flat round (level in the effect's frame)

struct EmitterSpec {
    std::string name = "emitter";
    float rate = 20.0f;   // particles a second while it plays (0: none)
    int burst = 0;        // particles at once when it starts
    EmitShape shape = EmitShape::Point;
    float radius = 0.0f;  // the sphere's or the disc's
    bool surface = false; // from the shape's surface (rim) only
    glm::vec3 direction{0.0f, 1.0f, 0.0f};
    float spread = 180.0f; // degrees off `direction` (180: every way)
    float speedMin = 1.0f, speedMax = 2.0f; // m/s
    float inherit = 0.0f;  // of the emitter's own velocity (what it is attached to)
    float orbitMin = 0.0f, orbitMax = 0.0f; // turns a second round the emitter's point, about the vertical
    float lifeMin = 0.3f, lifeMax = 0.6f;   // seconds
    float gravity = 0.0f;  // m/s^2 down
    float drag = 0.0f;     // per second
    float size = 0.08f;    // metres across, times sizeCurve
    Curve sizeCurve;
    Gradient colour;
    float fadeFrom = 0.6f; // the life's fraction after which it dithers out
    // A trail: the particle's last positions, drawn as a dotted ribbon fading to its tail.
    float trailTime = 0.0f;  // seconds it spans (0: none)
    float trailSize = 0.05f; // metres across at the head
    glm::vec4 trailColour{1.0f};
};

struct EffectSpec {
    std::string name;
    float duration = 0.0f; // seconds it emits once started (0: until stopped)
    std::vector<EmitterSpec> emitters;
};
using EffectPtr = std::shared_ptr<const EffectSpec>;

// JSON (the file's layout: docs/engine/particles.md).
std::string effectToJson(const EffectSpec& effect);
bool effectFromJson(std::string_view text, EffectSpec& out, std::string& error);

// The game's effects: every assets/effects/<name>.json, loaded on first use. An edit (set) replaces
// the effect for what starts it next; save writes it to the source tree and next to the executable.
std::vector<std::string> effectNames();
EffectPtr effect(std::string_view name); // null: no such file, or it does not parse (logged)
void setEffect(const EffectSpec& effect); // in memory (the studio's edits), until saved
bool saveEffect(std::string_view name, std::string& message);
bool reloadEffect(std::string_view name, std::string& message);
std::uint64_t effectsVersion(); // bumped by every set / reload (the tab, the preview)

} // namespace dangine::particles
