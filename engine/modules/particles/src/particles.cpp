#include <dangine/particles/particles.h>

#include <dangine/components.h>
#include <dangine/console.h>
#include <dangine/devtools.h>
#include <dangine/renderer.h>

#include <algorithm>
#include <cmath>
#include <format>
#include <stdexcept>

namespace dangine::particles {

namespace {
constexpr float kPi = 3.14159265358979f;

// A unit vector at most `spread` degrees off `dir`, for two uniform numbers.
glm::vec3 inCone(const glm::vec3& dir, float spread, float u, float v) {
    const float cosMax = std::cos(std::clamp(spread, 0.0f, 180.0f) * kPi / 180.0f);
    const float c = 1.0f - u * (1.0f - cosMax); // uniform on the cap
    const float s = std::sqrt(std::max(0.0f, 1.0f - c * c));
    const float phi = 2.0f * kPi * v;
    const float len = glm::length(dir);
    const glm::vec3 w = len > 1e-6f ? dir / len : glm::vec3(0.0f, 1.0f, 0.0f);
    const glm::vec3 a = std::abs(w.y) < 0.9f ? glm::vec3(0.0f, 1.0f, 0.0f) : glm::vec3(1.0f, 0.0f, 0.0f);
    const glm::vec3 x = glm::normalize(glm::cross(a, w));
    const glm::vec3 y = glm::cross(w, x);
    return w * c + (x * std::cos(phi) + y * std::sin(phi)) * s;
}
} // namespace

float ParticleSystem::unit() { // xorshift64*
    rng_ ^= rng_ >> 12, rng_ ^= rng_ << 25, rng_ ^= rng_ >> 27;
    return static_cast<float>((rng_ * 0x2545F4914F6CDD1Dull) >> 40) / static_cast<float>(1ull << 24);
}

void ParticleSystem::define(const BurstSpec& spec) { specs_[spec.name] = spec; }

const BurstSpec* ParticleSystem::find(const std::string& name) const {
    auto it = specs_.find(name);
    return it == specs_.end() ? nullptr : &it->second;
}

int ParticleSystem::burst(const std::string& name, const glm::vec3& at, float floor) {
    const BurstSpec* spec = find(name);
    return spec ? burst(*spec, at, floor) : 0;
}

int ParticleSystem::burst(const BurstSpec& spec, const glm::vec3& at, float floor) {
    const int n = static_cast<int>(std::min<std::size_t>(static_cast<std::size_t>(std::max(spec.count, 0)), cap - std::min(cap, live_.size())));
    for (int i = 0; i < n; ++i) {
        Particle p;
        const float u = unit(), v = unit();
        p.velocity = inCone(spec.direction, spec.spread, u, v) * (spec.speedMin + (spec.speedMax - spec.speedMin) * unit());
        p.position = p.previous = at;
        p.life = std::max(1e-3f, spec.lifeMin + (spec.lifeMax - spec.lifeMin) * unit());
        p.sizeStart = spec.sizeStart, p.sizeEnd = spec.sizeEnd;
        p.colorStart = spec.colorStart, p.colorEnd = spec.colorEnd;
        p.gravity = spec.gravity, p.drag = spec.drag, p.fadeFrom = spec.fadeFrom, p.bounce = spec.bounce;
        p.floor = floor;
        live_.push_back(p);
    }
    spawned_ += static_cast<std::uint64_t>(n);
    return n;
}

void ParticleSystem::emit(const EffectPtr& effect, int index, const glm::vec3& at, const glm::vec3& velocity, float yawDeg, int count) {
    const EmitterSpec& e = effect->emitters[static_cast<std::size_t>(index)];
    const float yc = std::cos(yawDeg * kPi / 180.0f), ys = std::sin(yawDeg * kPi / 180.0f);
    auto turn = [&](const glm::vec3& v) { return glm::vec3(v.x * yc + v.z * ys, v.y, -v.x * ys + v.z * yc); }; // +Z to the heading
    const int n = static_cast<int>(std::min<std::size_t>(static_cast<std::size_t>(std::max(count, 0)), cap - std::min(cap, live_.size())));
    const float len = glm::length(e.direction);
    const glm::vec3 axis = len > 1e-6f ? e.direction / len : glm::vec3(0.0f, 1.0f, 0.0f);
    for (int i = 0; i < n; ++i) {
        Particle p;
        glm::vec3 offset{0.0f}, out = inCone(axis, e.spread, unit(), unit());
        if (e.shape == EmitShape::Sphere) {
            const glm::vec3 d = inCone(axis, 180.0f, unit(), unit());
            offset = d * e.radius * (e.surface ? 1.0f : std::cbrt(unit()));
            if (e.surface && e.spread >= 180.0f) out = d; // thrown off the surface, outwards
        } else if (e.shape == EmitShape::Disc) {
            const float phi = 2.0f * kPi * unit();
            const glm::vec3 d(std::cos(phi), 0.0f, std::sin(phi));
            offset = d * e.radius * (e.surface ? 1.0f : std::sqrt(unit()));
            if (e.surface && e.spread >= 180.0f) out = d; // off the rim, outwards
        }
        offset = turn(offset), out = turn(out);
        p.position = p.previous = at + offset;
        p.centre = at;
        p.velocity = out * (e.speedMin + (e.speedMax - e.speedMin) * unit()) + velocity * e.inherit;
        p.orbit = 2.0f * kPi * (e.orbitMin + (e.orbitMax - e.orbitMin) * unit());
        p.life = std::max(1e-3f, e.lifeMin + (e.lifeMax - e.lifeMin) * unit());
        p.size = e.size;
        p.sizeStart = p.sizeEnd = e.size;
        p.colorStart = p.colorEnd = e.colour.at(0.0f);
        p.gravity = e.gravity, p.drag = e.drag, p.fadeFrom = e.fadeFrom;
        p.effect = effect, p.emitter = index;
        live_.push_back(std::move(p));
    }
    spawned_ += static_cast<std::uint64_t>(n);
}

std::uint32_t ParticleSystem::start(const EffectPtr& effect, const glm::vec3& at, const glm::vec3& velocity, float yawDeg) {
    if (!effect) return 0;
    Instance in;
    in.id = nextId_++;
    if (nextId_ == 0) nextId_ = 1;
    in.effect = effect, in.at = at, in.velocity = velocity, in.yawDeg = yawDeg;
    in.owed.assign(effect->emitters.size(), 0.0f);
    instances_.push_back(std::move(in));
    return instances_.back().id;
}

void ParticleSystem::move(std::uint32_t id, const glm::vec3& at, const glm::vec3& velocity, float yawDeg) {
    for (Instance& in : instances_)
        if (in.id == id) in.at = at, in.velocity = velocity, in.yawDeg = yawDeg;
}

void ParticleSystem::stop(std::uint32_t id) {
    std::erase_if(instances_, [id](const Instance& in) { return in.id == id; });
    std::erase_if(attached_, [id](const Attached& a) { return a.id == id; });
}

bool ParticleSystem::playing(std::uint32_t id) const {
    return std::any_of(instances_.begin(), instances_.end(), [id](const Instance& in) { return in.id == id; });
}

std::uint32_t ParticleSystem::attach(EntityId entity, const EffectPtr& effect, const glm::vec3& offset) {
    const std::uint32_t id = start(effect, glm::vec3(0.0f));
    if (id) attached_.push_back({entity, id, offset, glm::vec3(0.0f), false});
    return id;
}

void ParticleSystem::follow(const Registry& registry, float dt) {
    for (Attached& a : attached_) {
        const Transform* t = registry.alive(a.entity) ? registry.get<Transform>(a.entity) : nullptr;
        if (!t) {
            std::erase_if(instances_, [id = a.id](const Instance& in) { return in.id == id; });
            a.id = 0; // dropped after the loop
            continue;
        }
        const glm::vec3 at = t->position + a.offset;
        const glm::vec3 velocity = a.placed && dt > 0.0f ? (at - a.last) / dt : glm::vec3(0.0f);
        move(a.id, at, velocity, t->yawDeg);
        a.last = at, a.placed = true;
    }
    std::erase_if(attached_, [](const Attached& a) { return a.id == 0; });
}

void ParticleSystem::update(float dt) {
    for (Instance& in : instances_) {
        if (in.effect->duration > 0.0f && in.age >= in.effect->duration) in.emitting = false;
        if (in.emitting) {
            for (std::size_t i = 0; i < in.effect->emitters.size(); ++i) {
                const EmitterSpec& e = in.effect->emitters[i];
                int n = in.started ? 0 : e.burst;
                in.owed[i] += e.rate * dt;
                const int due = static_cast<int>(in.owed[i]);
                in.owed[i] -= static_cast<float>(due);
                emit(in.effect, static_cast<int>(i), in.at, in.velocity, in.yawDeg, n + due);
            }
            in.started = true;
        }
        in.age += dt;
    }
    // A timed effect ends when it stops emitting (its particles live out); attached ones go with it.
    std::erase_if(instances_, [](const Instance& in) { return !in.emitting; });
    std::erase_if(attached_, [this](const Attached& a) { return !playing(a.id); });

    for (Particle& p : live_) {
        p.previous = p.position;
        p.age += dt;
        p.velocity.y -= p.gravity * dt;
        p.velocity *= std::max(0.0f, 1.0f - p.drag * dt);
        if (p.orbit != 0.0f) { // turn the position and the velocity about the vertical through the centre
            const float c = std::cos(p.orbit * dt), s = std::sin(p.orbit * dt);
            const glm::vec3 r = p.position - p.centre;
            p.position = p.centre + glm::vec3(r.x * c - r.z * s, r.y, r.x * s + r.z * c);
            p.velocity = glm::vec3(p.velocity.x * c - p.velocity.z * s, p.velocity.y, p.velocity.x * s + p.velocity.z * c);
        }
        p.position += p.velocity * dt;
        if (p.effect) {
            const EmitterSpec& e = p.effect->emitters[static_cast<std::size_t>(p.emitter)];
            if (e.trailTime > 0.0f) { // a point every trailTime / kTrail seconds, newest first
                p.trailClock += dt;
                const float step = e.trailTime / Particle::kTrail;
                if (p.trailCount == 0 || p.trailClock >= step) {
                    p.trailClock = 0.0f;
                    std::copy_backward(p.trail.begin(), p.trail.end() - 1, p.trail.end());
                    p.trail[0] = p.previous;
                    p.trailCount = std::min(p.trailCount + 1, Particle::kTrail);
                }
            }
        }
        if (p.position.y < p.floor) {
            p.position.y = p.floor;
            p.velocity.y = -p.velocity.y * p.bounce;
            p.velocity.x *= 0.6f, p.velocity.z *= 0.6f;
        }
    }
    std::erase_if(live_, [](const Particle& p) { return p.age >= p.life; });
}

void ParticleSystem::clear() { live_.clear(), instances_.clear(), attached_.clear(); }

void ParticleSystem::stopAll() { instances_.clear(), attached_.clear(); }

void ParticleSystem::draw(Renderer& r, float alpha) {
    if (texturesOf_ != &r) { // a 4 x 4 ordered dither: every pixel, then 3/4, 1/2, 1/4 of them
        static const int bayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
        for (int level = 0; level < 4; ++level) {
            std::uint8_t rgba[4 * 4 * 4];
            for (int y = 0; y < 4; ++y) {
                for (int x = 0; x < 4; ++x) {
                    std::uint8_t* px = rgba + (y * 4 + x) * 4;
                    px[0] = px[1] = px[2] = 255;
                    px[3] = bayer[y][x] < 16 - level * 4 ? 255 : 0;
                }
            }
            textures_[level] = r.createTexture(4, 4, rgba);
        }
        texturesOf_ = &r;
    }
    SpriteStyle style;
    style.facing = SpriteFacing::Camera;
    drawn_ = 0, trailDots_ = 0;
    sprites(alpha, [&](const Sprite& sp) {
        style.lift = -sp.size * 0.5f; // centred on its point
        r.sprites().drawSprite(textures_[sp.level], sp.at, glm::vec2(sp.size), {0.0f, 0.0f, 1.0f, 1.0f}, sp.colour, style);
        ++(sp.trail ? trailDots_ : drawn_);
    });
}

void ParticleSystem::sprites(float alpha, const std::function<void(const Sprite&)>& fn) const {
    auto ditherLevel = [](float fade) { return std::clamp(static_cast<int>(fade * 4.0f), 0, 3); }; // 0 solid .. 3 a quarter
    for (const Particle& p : live_) {
        const float k = std::clamp(p.age / p.life, 0.0f, 1.0f);
        float size = p.sizeStart + (p.sizeEnd - p.sizeStart) * k;
        glm::vec4 tint = p.colorStart + (p.colorEnd - p.colorStart) * k;
        if (p.effect) {
            const EmitterSpec& e = p.effect->emitters[static_cast<std::size_t>(p.emitter)];
            size = p.size * e.sizeCurve.at(k);
            tint = e.colour.at(k);
            if (e.trailTime > 0.0f && p.trailCount > 0) { // dots from the particle back, shrinking and thinning
                const glm::vec3 head = p.previous + (p.position - p.previous) * alpha;
                glm::vec3 from = head;
                const float lifeFade = k > p.fadeFrom && p.fadeFrom < 1.0f ? (k - p.fadeFrom) / (1.0f - p.fadeFrom) : 0.0f;
                for (int i = 0; i < p.trailCount; ++i) {
                    const glm::vec3 to = p.trail[static_cast<std::size_t>(i)];
                    const float spacing = std::max(e.trailSize * 0.5f, 1e-3f);
                    const int dots = std::clamp(static_cast<int>(glm::length(to - from) / spacing), 1, 8);
                    for (int d = 1; d <= dots; ++d) {
                        const float along = (static_cast<float>(i) + static_cast<float>(d) / dots) / Particle::kTrail; // 0 head .. 1 tail
                        const float w = e.trailSize * (1.0f - along);
                        if (w <= 1e-4f) continue;
                        const glm::vec4 c = e.trailColour;
                        const float fade = 1.0f - c.a * (1.0f - along) * (1.0f - lifeFade);
                        if (fade >= 1.0f) continue;
                        fn({from + (to - from) * (static_cast<float>(d) / dots), w, glm::vec4(glm::vec3(c), 1.0f), ditherLevel(fade), true});
                    }
                    from = to;
                }
            }
            if (size <= 1e-4f || tint.a <= 0.0f) continue;
        }
        int level = 0;
        if (k > p.fadeFrom && p.fadeFrom < 1.0f) level = std::min(3, 1 + static_cast<int>((k - p.fadeFrom) / (1.0f - p.fadeFrom) * 3.0f));
        fn({p.previous + (p.position - p.previous) * alpha, size, tint, level, false});
    }
}

namespace {
bool number(const std::string& text, float& out) {
    try {
        std::size_t used = 0;
        out = std::stof(text, &used);
        return used == text.size();
    } catch (const std::exception&) {
        return false;
    }
}
} // namespace

void registerParticles(ParticleSystem& system) {
    ParticleSystem* ps = &system;
    watch("pt_count", [ps] { return static_cast<double>(ps->count()); }, "particles: alive now");
    watch("pt_spawned", [ps] { return static_cast<double>(ps->spawned()); }, "particles: made since start");
    watch("pt_drawn", [ps] { return static_cast<double>(ps->drawn()); }, "particles: drawn by the last frame");
    watch("pt_effects", [ps] { return static_cast<double>(ps->effectsPlaying()); }, "particles: effects playing now");
    watch("pt_trail_dots", [ps] { return static_cast<double>(ps->trailDots()); }, "particles: trail dots drawn by the last frame");
    Console& con = console();
    con.addCommand("pt_play", "pt_play <effect> x y z [yaw]: start an effect (assets/effects/<effect>.json) at a point; prints its id",
                   [ps](const Console::Args& a, std::string& out) {
                       glm::vec3 at;
                       float yaw = 0.0f;
                       if (a.size() < 5 || !number(a[2], at.x) || !number(a[3], at.y) || !number(a[4], at.z) || (a.size() > 5 && !number(a[5], yaw)))
                           return void(out += "usage: pt_play <effect> x y z [yaw]\n");
                       const EffectPtr fx = effect(a[1]);
                       if (!fx) return void(out += std::format("no effect '{}' (pt_effect_list)\n", a[1]));
                       out += std::format("{}\n", ps->start(fx, at, glm::vec3(0.0f), yaw));
                   });
    con.addCommand("pt_stop", "pt_stop <id|all>: stop a playing effect (its particles live out)", [ps](const Console::Args& a, std::string& out) {
        if (a.size() < 2) return void(out += "usage: pt_stop <id|all>\n");
        if (a[1] == "all") {
            ps->stopAll();
            return void(out += "ok\n");
        }
        float id = 0.0f;
        if (!number(a[1], id)) return void(out += "usage: pt_stop <id|all>\n");
        ps->stop(static_cast<std::uint32_t>(id));
        out += "ok\n";
    });
    con.addCommand("pt_effect_list", "pt_effect_list: the effects in assets/effects", [](const Console::Args&, std::string& out) {
        for (const std::string& name : effectNames()) {
            const EffectPtr fx = effect(name);
            out += fx ? std::format("{}: {} emitter(s), duration {}\n", name, fx->emitters.size(), fx->duration) : name + ": does not load\n";
        }
    });
    con.addCommand("pt_burst", "pt_burst <name> x y z [floor]: throw a defined particle burst from a point (floor: the height they stop at)",
                   [ps](const Console::Args& a, std::string& out) {
                       glm::vec3 at;
                       float floor = -std::numeric_limits<float>::infinity();
                       if (a.size() < 5 || !number(a[2], at.x) || !number(a[3], at.y) || !number(a[4], at.z) || (a.size() > 5 && !number(a[5], floor)))
                           return void(out += "usage: pt_burst <name> x y z [floor]\n");
                       if (!ps->find(a[1])) return void(out += std::format("no burst '{}' (pt_list)\n", a[1]));
                       out += std::format("{} particles\n", ps->burst(a[1], at, floor));
                   });
    con.addCommand("pt_clear", "pt_clear: remove every live particle and stop every effect", [ps](const Console::Args&, std::string& out) {
        ps->clear();
        out += "ok\n";
    });
    con.addCommand("pt_list", "pt_list: the defined particle bursts", [ps](const Console::Args&, std::string& out) {
        for (const auto& [name, b] : ps->specs())
            out += std::format("{}: {} particles, speed {}..{}, life {}..{} s, gravity {}\n", name, b.count, b.speedMin, b.speedMax,
                               b.lifeMin, b.lifeMax, b.gravity);
    });
}

} // namespace dangine::particles
