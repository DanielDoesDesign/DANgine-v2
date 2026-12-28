#pragma once
// dangine_particles: sprite particles for hits, explosions and the like. A burst throws `count`
// particles from a point, each with a random speed in a cone (or every way), a lifetime, gravity
// and drag; they shrink and change colour over their life and fade out in an ordered dither (the
// sprite batch has no blending: cut-out pixels, as the blob shadows). Simulated in the fixed tick,
// drawn between ticks at blended positions. Not entities: one pool, cheap to fill and empty.
//
//   ParticleSystem particles;
//   registerParticles(particles);                         // watches pt_*, commands pt_burst, pt_clear
//   particles.define({.name = "spark", .count = 12, ...});
//   particles.burst("spark", where);                      // from an onHit subscriber, say
//   particles.update(dt);                                 // every tick
//   particles.draw(renderer, frame.alpha);                // after the level, with its camera
#include <dangine/particles/effect.h>
#include <dangine/registry.h>

#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <array>

#include <cstdint>
#include <functional>
#include <limits>
#include <map>
#include <string>
#include <vector>

namespace dangine {
class Renderer;
}

namespace dangine::particles {

// How a burst throws its particles.
struct BurstSpec {
    std::string name;
    int count = 16;
    float speedMin = 1.0f, speedMax = 3.0f; // m/s
    float lifeMin = 0.3f, lifeMax = 0.6f;   // seconds
    float sizeStart = 0.08f, sizeEnd = 0.02f; // metres across, over the life
    glm::vec4 colorStart{1.0f, 0.9f, 0.5f, 1.0f};
    glm::vec4 colorEnd{1.0f, 0.3f, 0.1f, 1.0f};
    float gravity = 4.9f;            // m/s^2 down
    float drag = 1.0f;               // per second: speed lost (v *= 1 - drag dt)
    glm::vec3 direction{0.0f, 1.0f, 0.0f};
    float spread = 180.0f;           // degrees off `direction` (180: every way)
    float fadeFrom = 0.6f;           // fraction of the life after which it dithers out
    float bounce = 0.3f;             // speed kept off the floor height a burst is given
};

// One live particle.
struct Particle {
    glm::vec3 position{0.0f}, previous{0.0f}, velocity{0.0f};
    float age = 0.0f, life = 1.0f;
    float sizeStart = 0.1f, sizeEnd = 0.1f;
    glm::vec4 colorStart{1.0f}, colorEnd{1.0f};
    float gravity = 0.0f, drag = 0.0f, fadeFrom = 1.0f, bounce = 0.0f;
    float floor = -std::numeric_limits<float>::infinity(); // it does not fall below this height
    // From an effect's emitter (null for a burst): its size curve, colour and trail.
    EffectPtr effect;
    int emitter = -1;
    float size = 0.0f;             // the emitter's, times its curve
    glm::vec3 centre{0.0f};        // the orbit's (where it was thrown from)
    float orbit = 0.0f;            // radians a second about the vertical through `centre`
    static constexpr int kTrail = 16;
    std::array<glm::vec3, kTrail> trail{}; // past positions, newest first
    int trailCount = 0;
    float trailClock = 0.0f;
};

class ParticleSystem {
public:
    // Named bursts (defining one again replaces it).
    void define(const BurstSpec& spec);
    const BurstSpec* find(const std::string& name) const;
    const std::map<std::string, BurstSpec, std::less<>>& specs() const { return specs_; }

    // Throws a burst from `at`; particles stop at the height `floor` (the ground under it, if known).
    // Returns how many were made (0 for an unknown name, or at the cap).
    int burst(const BurstSpec& spec, const glm::vec3& at, float floor = -std::numeric_limits<float>::infinity());
    int burst(const std::string& name, const glm::vec3& at, float floor = -std::numeric_limits<float>::infinity());

    // Effects (effect.h): start one at a point (it emits for its duration, or until stopped), move it
    // (the point, the velocity its emitters inherit and its heading: emitters' directions and shapes
    // are in the effect's frame, +Z forward, turned by `yawDeg` as Transform::yawDeg), stop it (its
    // particles live out). Ids are never 0.
    std::uint32_t start(const EffectPtr& effect, const glm::vec3& at, const glm::vec3& velocity = glm::vec3(0.0f), float yawDeg = 0.0f);
    void move(std::uint32_t id, const glm::vec3& at, const glm::vec3& velocity, float yawDeg = 0.0f);
    void stop(std::uint32_t id);
    void stopAll();
    bool playing(std::uint32_t id) const;
    std::size_t effectsPlaying() const { return instances_.size(); }
    // An effect on an entity: it follows the entity's Transform (its velocity from tick to tick, its yaw) and
    // stops when the entity is gone or loses its Transform. follow() each tick before update().
    std::uint32_t attach(EntityId entity, const EffectPtr& effect, const glm::vec3& offset = glm::vec3(0.0f));
    void follow(const Registry& registry, float dt);

    // Ages, moves and drops the dead (the fixed tick); effects emit.
    void update(float dt);
    // Queues every live particle as a camera-facing sprite, blended `alpha` between the last two
    // ticks. Makes its textures on first use.
    void draw(Renderer& r, float alpha);
    // What draw queues, without a renderer (the studio's preview): every particle and trail dot as a
    // square `size` across at `at`, its dither level (0 solid, then 3/4, 1/2, 1/4 of the pixels).
    struct Sprite {
        glm::vec3 at{0.0f};
        float size = 0.0f;
        glm::vec4 colour{1.0f};
        int level = 0;
        bool trail = false;
    };
    void sprites(float alpha, const std::function<void(const Sprite&)>& fn) const;
    void clear(); // every particle, and every effect (a level load: entity ids come again)

    std::size_t count() const { return live_.size(); }
    const std::vector<Particle>& live() const { return live_; }
    std::uint64_t spawned() const { return spawned_; } // since start
    std::size_t drawn() const { return drawn_; }       // by the last draw
    std::size_t cap = 4096;                            // live particles at most
    void seed(std::uint64_t s) { rng_ = s; }

private:
    float unit(); // [0, 1)
    void emit(const EffectPtr& effect, int emitter, const glm::vec3& at, const glm::vec3& velocity, float yawDeg, int count);

    struct Instance {
        std::uint32_t id = 0;
        EffectPtr effect;
        glm::vec3 at{0.0f}, velocity{0.0f};
        float yawDeg = 0.0f, age = 0.0f;
        bool emitting = true, started = false;
        std::vector<float> owed; // per emitter: particles due but not yet made (a rate's fractions)
    };
    struct Attached {
        EntityId entity = kNoEntity;
        std::uint32_t id = 0;
        glm::vec3 offset{0.0f}, last{0.0f};
        bool placed = false;
    };
    std::vector<Instance> instances_;
    std::vector<Attached> attached_;
    std::uint32_t nextId_ = 1;

    std::map<std::string, BurstSpec, std::less<>> specs_;
    std::vector<Particle> live_;
    std::uint64_t spawned_ = 0, rng_ = 0x2545F4914F6CDD1Dull;
    std::size_t drawn_ = 0, trailDots_ = 0;
public:
    std::size_t trailDots() const { return trailDots_; } // trail dots drawn by the last frame
private:
    std::uint32_t textures_[4] = {0, 0, 0, 0}; // fully solid, then 3/4, 1/2, 1/4 of the pixels
    Renderer* texturesOf_ = nullptr;
};

// Watches pt_count, pt_spawned, pt_drawn, pt_effects, pt_trail_dots; commands pt_burst <name> x y z,
// pt_clear, pt_list, pt_play <effect> x y z [yaw], pt_stop <id|all>, pt_effect_list.
// The system must outlive the program's watches (keep it in the game).
void registerParticles(ParticleSystem& system);

} // namespace dangine::particles
