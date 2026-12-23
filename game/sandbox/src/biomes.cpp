#include "biomes.h"

#include "game_context.h"
#include "hud.h"
#include "player.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <format>

using dangine::Entity;
using nlohmann::json;

namespace {

glm::vec3 vec3Or(const json& j, glm::vec3 fallback) {
    return j.is_array() && j.size() == 3 ? glm::vec3(j[0].get<float>(), j[1].get<float>(), j[2].get<float>()) : fallback;
}

const char* roman(int n) {
    static const char* numerals[] = {"0", "I", "II", "III", "IV", "V", "VI", "VII"};
    return numerals[std::clamp(n, 0, 7)];
}

// Stat multipliers per level above 1.
constexpr float kHpPerLevel = 0.55f;
constexpr float kDamagePerLevel = 0.35f;
constexpr float kSpeedPerLevel = 0.06f;

} // namespace

int BiomeMap::at(glm::vec2 xz) const {
    int best = -1;
    float bestDist = 1e30f;
    for (std::size_t i = 0; i < biomes.size(); ++i) {
        const float d = glm::length(xz - biomes[i].centre);
        if (d < bestDist) {
            bestDist = d;
            best = static_cast<int>(i);
        }
    }
    return best;
}

std::vector<float> BiomeMap::weights(glm::vec2 xz) const {
    // Each biome's weight falls off with how much further its seed is than the nearest one:
    // inside a region it owns the point; across a border the two share it over `blend` metres.
    std::vector<float> w(biomes.size(), 0.0f);
    if (biomes.empty()) return w;
    float nearest = 1e30f;
    for (const Biome& b : biomes) nearest = std::min(nearest, glm::length(xz - b.centre));
    float sum = 0.0f;
    for (std::size_t i = 0; i < biomes.size(); ++i) {
        const float extra = glm::length(xz - biomes[i].centre) - nearest;
        w[i] = std::max(0.0f, 1.0f - extra / blend);
        w[i] *= w[i];
        sum += w[i];
    }
    for (float& v : w) v /= sum;
    return w;
}

BiomeMap parseBiomes(const json& list) {
    BiomeMap map;
    for (const json& b : list) {
        Biome biome;
        biome.name = b.value("name", "Wilds");
        biome.danger = b.value("danger", 1);
        biome.centre = {b.at("centre")[0].get<float>(), b.at("centre")[1].get<float>()};
        biome.groundTint = vec3Or(b.value("tint", json()), biome.groundTint);
        biome.heightScale = b.value("heightScale", 1.0f);
        biome.heightOffset = b.value("heightOffset", 0.0f);
        biome.fogColor = vec3Or(b.value("fog", json()), biome.fogColor);
        biome.fogEnd = b.value("fogEnd", biome.fogEnd);
        map.biomes.push_back(std::move(biome));
    }
    return map;
}

void shapeTerrain(dangine::Heightfield& hf, const BiomeMap& biomes, float borderWidth, float borderHeight) {
    const float w = hf.width(), d = hf.depth();
    for (int r = 0; r < hf.rows; ++r) {
        for (int c = 0; c < hf.cols; ++c) {
            const glm::vec2 p(static_cast<float>(c) * hf.cellSize, static_cast<float>(r) * hf.cellSize);
            float& h = hf.at(c, r);
            if (!biomes.empty()) {
                const std::vector<float> wt = biomes.weights(p);
                float scale = 0.0f, offset = 0.0f;
                for (std::size_t i = 0; i < wt.size(); ++i) {
                    scale += wt[i] * biomes.biomes[i].heightScale;
                    offset += wt[i] * biomes.biomes[i].heightOffset;
                }
                h = h * scale + offset;
            }
            if (borderWidth > 0.0f) { // mountains close the world in
                const float edge = std::min({p.x, p.y, w - p.x, d - p.y});
                const float t = std::clamp(1.0f - edge / borderWidth, 0.0f, 1.0f);
                h += t * t * borderHeight;
            }
        }
    }
}

int dangerAt(const GameContext& ctx, const glm::vec3& position) {
    if (ctx.biomes.empty()) return ctx.danger;
    const int i = ctx.biomes.at({position.x, position.z});
    return i < 0 ? ctx.danger : ctx.biomes.biomes[static_cast<std::size_t>(i)].danger;
}

void levelMonsters(GameContext& ctx) {
    std::vector<Entity> fresh;
    ctx.registry.each<Brain, Transform>([&](Entity e, Brain&, Transform&) {
        if (!ctx.registry.has<Level>(e)) fresh.push_back(e);
    });
    for (Entity e : fresh) {
        const int level = std::max(1, dangerAt(ctx, ctx.registry.get<Transform>(e)->position));
        ctx.registry.add<Level>(e, {level});
        const float up = static_cast<float>(level - 1);
        if (Health* h = ctx.registry.get<Health>(e)) {
            h->max *= 1.0f + kHpPerLevel * up;
            h->hp = h->max;
        }
        if (Attacker* a = ctx.registry.get<Attacker>(e)) a->damage *= 1.0f + kDamagePerLevel * up;
        if (Body* b = ctx.registry.get<Body>(e)) b->settings.walkSpeed *= 1.0f + kSpeedPerLevel * up;
        if (Brain* br = ctx.registry.get<Brain>(e)) br->sightRange += up;
        if (Loot* l = ctx.registry.get<Loot>(e)) l->count = std::max(l->count, 1 + level / 2); // richer pickings, but not a fortune
        if (Bounty* b = ctx.registry.get<Bounty>(e)) b->xp = b->xp * (level + 1) / 2; // x1, x1.5, x2, ...
    }
}

void regionSystem(GameContext& ctx, float dt) {
    if (ctx.biomes.empty() || !ctx.player) return;
    const glm::vec3 pos = ctx.player->body().position;
    const int region = ctx.biomes.at({pos.x, pos.z});
    // Hysteresis: a new region counts once you are ~2.5 m past the border, so walking along it
    // doesn't flicker the banner.
    bool changed = region != ctx.region && region >= 0;
    if (changed && ctx.region >= 0 && ctx.region < static_cast<int>(ctx.biomes.biomes.size())) {
        const glm::vec2 xz(pos.x, pos.z);
        const float dOld = glm::length(xz - ctx.biomes.biomes[static_cast<std::size_t>(ctx.region)].centre);
        const float dNew = glm::length(xz - ctx.biomes.biomes[static_cast<std::size_t>(region)].centre);
        changed = dOld - dNew > 5.0f;
    }
    if (changed) {
        const Biome& b = ctx.biomes.biomes[static_cast<std::size_t>(region)];
        const bool first = ctx.region < 0;
        ctx.region = region;
        ctx.hud->banner(b.name, std::format("Danger {}", roman(b.danger)));
        ctx.hud->setTitle(b.name);
        if (!first) ctx.hud->message(std::format("You enter {}.", b.name));
    }
    // Fog and horizon drift toward the blend of the regions around the player.
    const std::vector<float> w = ctx.biomes.weights({pos.x, pos.z});
    glm::vec3 fog(0.0f);
    float end = 0.0f;
    for (std::size_t i = 0; i < w.size(); ++i) {
        fog += w[i] * ctx.biomes.biomes[i].fogColor;
        end += w[i] * ctx.biomes.biomes[i].fogEnd;
    }
    const float k = 1.0f - std::exp(-dt * 1.5f); // a couple of seconds to settle
    ctx.view.fog.color = glm::mix(ctx.view.fog.color, fog, k);
    ctx.view.fog.end = glm::mix(ctx.view.fog.end, end, k);
    ctx.view.clearColor = ctx.view.fog.color;
    if (ctx.view.sky) ctx.view.sky->horizon = ctx.view.fog.color * 1.1f;
}
