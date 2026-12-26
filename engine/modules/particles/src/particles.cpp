#include <dangine/particles/particles.h>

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

void ParticleSystem::update(float dt) {
    for (Particle& p : live_) {
        p.previous = p.position;
        p.age += dt;
        p.velocity.y -= p.gravity * dt;
        p.velocity *= std::max(0.0f, 1.0f - p.drag * dt);
        p.position += p.velocity * dt;
        if (p.position.y < p.floor) {
            p.position.y = p.floor;
            p.velocity.y = -p.velocity.y * p.bounce;
            p.velocity.x *= 0.6f, p.velocity.z *= 0.6f;
        }
    }
    std::erase_if(live_, [](const Particle& p) { return p.age >= p.life; });
}

void ParticleSystem::clear() { live_.clear(); }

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
    drawn_ = 0;
    for (const Particle& p : live_) {
        const float k = std::clamp(p.age / p.life, 0.0f, 1.0f);
        const float size = p.sizeStart + (p.sizeEnd - p.sizeStart) * k;
        const glm::vec4 tint = p.colorStart + (p.colorEnd - p.colorStart) * k;
        int level = 0;
        if (k > p.fadeFrom && p.fadeFrom < 1.0f) level = std::min(3, 1 + static_cast<int>((k - p.fadeFrom) / (1.0f - p.fadeFrom) * 3.0f));
        style.lift = -size * 0.5f; // centred on the particle
        const glm::vec3 at = p.previous + (p.position - p.previous) * alpha;
        r.drawSprite(textures_[level], at, glm::vec2(size), {0.0f, 0.0f, 1.0f, 1.0f}, tint, style);
        ++drawn_;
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
    Console& con = console();
    con.addCommand("pt_burst", "pt_burst <name> x y z [floor]: throw a defined particle burst from a point (floor: the height they stop at)",
                   [ps](const Console::Args& a, std::string& out) {
                       glm::vec3 at;
                       float floor = -std::numeric_limits<float>::infinity();
                       if (a.size() < 5 || !number(a[2], at.x) || !number(a[3], at.y) || !number(a[4], at.z) || (a.size() > 5 && !number(a[5], floor)))
                           return void(out += "usage: pt_burst <name> x y z [floor]\n");
                       if (!ps->find(a[1])) return void(out += std::format("no burst '{}' (pt_list)\n", a[1]));
                       out += std::format("{} particles\n", ps->burst(a[1], at, floor));
                   });
    con.addCommand("pt_clear", "pt_clear: remove every live particle", [ps](const Console::Args&, std::string& out) {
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
