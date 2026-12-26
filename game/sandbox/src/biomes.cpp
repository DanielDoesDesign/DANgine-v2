#include "biomes.h"

#include "game_context.h"
#include "hud.h"
#include <dangine/player.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <format>

using dangine::EntityId;
using nlohmann::json;

namespace {

const char* roman(int n) {
    static const char* numerals[] = {"0", "I", "II", "III", "IV", "V", "VI", "VII"};
    return numerals[std::clamp(n, 0, 7)];
}

// Stat multipliers per level above 1.
constexpr float kHpPerLevel = 0.55f;
constexpr float kDamagePerLevel = 0.35f;
constexpr float kSpeedPerLevel = 0.06f;

} // namespace

std::vector<int> parseBiomeDanger(const json& list) {
    std::vector<int> danger;
    for (const json& b : list) danger.push_back(b.value("danger", 1));
    return danger;
}

int dangerAt(const GameContext& ctx, const glm::vec3& position) {
    const dangine::BiomeMap& biomes = ctx.scene.world.biomes;
    if (biomes.empty()) return ctx.danger;
    const int i = biomes.at({position.x, position.z});
    return i < 0 || i >= static_cast<int>(ctx.biomeDanger.size()) ? ctx.danger : ctx.biomeDanger[static_cast<std::size_t>(i)];
}

void levelMonsters(GameContext& ctx) {
    std::vector<EntityId> fresh;
    ctx.scene.registry.each<Brain, dangine::Transform>([&](EntityId e, Brain&, dangine::Transform&) {
        if (!ctx.scene.registry.has<Level>(e)) fresh.push_back(e);
    });
    for (EntityId e : fresh) {
        const int level = std::max(1, dangerAt(ctx, ctx.scene.registry.get<dangine::Transform>(e)->position));
        ctx.scene.registry.add<Level>(e, {level});
        const float up = static_cast<float>(level - 1);
        if (Health* h = ctx.scene.registry.get<Health>(e)) {
            h->max *= 1.0f + kHpPerLevel * up;
            h->hp = h->max;
        }
        if (Attacker* a = ctx.scene.registry.get<Attacker>(e)) a->damage *= 1.0f + kDamagePerLevel * up;
        if (dangine::Body* b = ctx.scene.registry.get<dangine::Body>(e)) b->settings.walkSpeed *= 1.0f + kSpeedPerLevel * up;
        if (Brain* br = ctx.scene.registry.get<Brain>(e)) br->sightRange += up;
        if (Loot* l = ctx.scene.registry.get<Loot>(e)) l->count = std::max(l->count, 1 + level / 2); // richer pickings, but not a fortune
        if (Bounty* b = ctx.scene.registry.get<Bounty>(e)) b->xp = b->xp * (level + 1) / 2; // x1, x1.5, x2, ...
    }
}

void regionSystem(GameContext& ctx, float dt) {
    if (ctx.scene.world.biomes.empty() || !ctx.scene.player) return;
    const glm::vec3 pos = ctx.scene.player->body().position;
    const int region = ctx.scene.world.biomes.at({pos.x, pos.z});
    // Hysteresis: a new region counts once you are ~2.5 m past the border, so walking along it
    // doesn't flicker the banner.
    bool changed = region != ctx.region && region >= 0;
    if (changed && ctx.region >= 0 && ctx.region < static_cast<int>(ctx.scene.world.biomes.biomes.size())) {
        const glm::vec2 xz(pos.x, pos.z);
        const float dOld = glm::length(xz - ctx.scene.world.biomes.biomes[static_cast<std::size_t>(ctx.region)].centre);
        const float dNew = glm::length(xz - ctx.scene.world.biomes.biomes[static_cast<std::size_t>(region)].centre);
        changed = dOld - dNew > 5.0f;
    }
    if (changed) {
        const dangine::Biome& b = ctx.scene.world.biomes.biomes[static_cast<std::size_t>(region)];
        const bool first = ctx.region < 0;
        ctx.region = region;
        ctx.hud->banner(b.name, std::format("Danger {}", roman(ctx.biomeDanger[static_cast<std::size_t>(region)])));
        ctx.hud->setTitle(b.name);
        if (!first) ctx.hud->message(std::format("You enter {}.", b.name));
    }
    // Fog and horizon drift toward the blend of the regions around the player.
    const std::vector<float> w = ctx.scene.world.biomes.weights({pos.x, pos.z});
    glm::vec3 fog(0.0f);
    float end = 0.0f;
    for (std::size_t i = 0; i < w.size(); ++i) {
        fog += w[i] * ctx.scene.world.biomes.biomes[i].fogColor;
        end += w[i] * ctx.scene.world.biomes.biomes[i].fogEnd;
    }
    const float k = 1.0f - std::exp(-dt * 1.5f); // a couple of seconds to settle
    ctx.scene.world.view.fog.color = glm::mix(ctx.scene.world.view.fog.color, fog, k);
    ctx.scene.world.view.fog.end = glm::mix(ctx.scene.world.view.fog.end, end, k);
    ctx.scene.world.view.clearColor = ctx.scene.world.view.fog.color;
    if (ctx.scene.world.view.sky) ctx.scene.world.view.sky->horizon = ctx.scene.world.view.fog.color * 1.1f;
}
